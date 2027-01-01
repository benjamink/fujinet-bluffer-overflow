// Command bluffer is the game server for Bluffer Overflow. It speaks a small
// line-based text protocol over HTTP GET (see PROTOCOL.md), which any client
// that can fetch a URL can use. All state is in memory.
package main

import (
	"context"
	"flag"
	"fmt"
	"log"
	"math/rand/v2"
	"net"
	"net/http"
	"os"
	"os/signal"
	"sort"
	"strconv"
	"strings"
	"sync"
	"syscall"
	"time"
)

const (
	maxRooms   = 500
	maxListed  = 8
	codeChars  = "ABCDEFGHJKLMNPQRSTUVWXZ" // no I or O, which look like digits, and no Y, in small letters a V
	tokenChars = "abcdefghjkmnpqrstuvwxyz23456789"
	watchToken = "W" // instead of a player's token: only look on
)

type server struct {
	mu        sync.Mutex
	rooms     map[string]*room
	questions []question
	board     *board
	now       func() time.Time
}

func newServer(qs []question) *server {
	return &server{rooms: map[string]*room{}, questions: qs, board: &board{}, now: time.Now}
}

func randomString(chars string, n int) string {
	b := make([]byte, n)
	for i := range b {
		b[i] = chars[rand.IntN(len(chars))]
	}
	return string(b)
}

func (s *server) tick() {
	s.mu.Lock()
	defer s.mu.Unlock()
	now := s.now()
	for code, r := range s.rooms {
		if !r.tick(now) {
			delete(s.rooms, code)
		}
	}
}

// players is how many people are playing; bots and those who are away don't count.
func (s *server) players() int {
	s.mu.Lock()
	defer s.mu.Unlock()
	n := 0
	for _, r := range s.rooms {
		for _, p := range r.players {
			if !p.bot() && p.active() {
				n++
			}
		}
	}
	return n
}

func (s *server) create(name string) (string, error) {
	if len(s.rooms) >= maxRooms {
		return "", gameError("THE SERVER IS FULL. TRY LATER")
	}
	code := randomString(codeChars, 4)
	for s.rooms[code] != nil {
		code = randomString(codeChars, 4)
	}
	r := &room{code: code, phase: phLobby, finished: s.board.add}
	reply, err := s.seat(r, name)
	if err == nil {
		s.rooms[code] = r
	}
	return reply, err
}

func (s *server) seat(r *room, name string) (string, error) {
	name = strings.ToUpper(clean(strings.ReplaceAll(name, ",", " "), maxName))
	if name == "" {
		return "", gameError("ENTER YOUR NAME FIRST")
	}
	p, err := r.join(name, randomString(tokenChars, 6), s.now())
	if err != nil {
		return "", err
	}
	return fmt.Sprintf("J%s|%s|%d\n.\n", r.code, p.token, p.slot), nil
}

// list has the games that can be joined, or those that can be watched.
func (s *server) list(watch bool) string {
	var open []*room
	for _, r := range s.rooms {
		joinable := r.phase == phLobby && len(r.players) < maxPlayers
		if (joinable || watch) && r.host != nil && r.host.active() {
			open = append(open, r)
		}
	}
	sort.Slice(open, func(i, j int) bool { return open[i].code < open[j].code })
	var b strings.Builder
	for i, r := range open {
		if i == maxListed {
			break
		}
		fmt.Fprintf(&b, "L%s|%d|%d|%s\n", r.code, len(r.players), maxPlayers, r.host.name)
	}
	b.WriteString(".\n")
	return b.String()
}

func (s *server) state(r *room, p *player, version string) string {
	now := s.now()
	if version == strconv.Itoa(r.version) {
		return fmt.Sprintf("=%d\n.\n", r.secondsLeft(now))
	}
	return r.state(p, now)
}

func (s *server) act(r *room, p *player, kind, number, arg string) (string, error) {
	now := s.now()
	ok := "K\n.\n"
	switch kind {
	case "S":
		return ok, r.start(p, s.questions, now)
	case "B":
		return ok, r.addBot()
	case "K":
		return ok, r.removeBot()
	case "P":
		if r.phase == phFinal {
			// Whoever left the table is not carried into the next game.
			for i := len(r.players) - 1; i >= 0; i-- {
				if r.players[i].gone {
					r.remove(r.players[i])
				}
			}
			r.enter(phLobby, 0, now)
		}
		return ok, nil
	case "Q":
		r.leave(p, now)
		return ok, nil
	}

	// The rest belong to one question; a late one must not hit the next.
	if number != strconv.Itoa(r.number) {
		return "", gameError("TOO LATE!")
	}
	need := map[string]phase{"C": phPick, "L": phWrite, "H": phWrite, "V": phVote}[kind]
	if need == 0 {
		return "", gameError("UNKNOWN REQUEST")
	}
	if r.phase != need {
		if p.done || kind == "C" {
			return ok, nil // repeated after its reply was lost
		}
		return "", gameError("TOO LATE!")
	}
	index, err := strconv.Atoi(arg)
	switch kind {
	case "C":
		if p != r.picker {
			return "", gameError("IT'S NOT YOUR PICK")
		}
		if err != nil || index < 0 || index >= len(r.categories) {
			return "", gameError("NO SUCH TOPIC")
		}
		r.pickCategory(index, now)
		return ok, nil
	case "L":
		return ok, r.submitLie(p, arg, now)
	case "H":
		return "H" + r.suggest(p) + "\n.\n", nil
	default:
		if err != nil {
			index = -1
		}
		return ok, r.submitVote(p, index, now)
	}
}

func (s *server) handle(path string, get func(string) string) (string, error) {
	s.mu.Lock()
	defer s.mu.Unlock()
	switch path {
	case "/l":
		return s.list(get("w") != ""), nil
	case "/n":
		return s.create(get("n"))
	case "/t":
		return s.board.state(strings.ToUpper(get("n"))), nil
	}
	r := s.rooms[strings.ToUpper(get("r"))]
	if r == nil {
		return "", gameError("NO GAME WITH THAT CODE")
	}
	if path == "/j" {
		return s.seat(r, get("n"))
	}
	// Watchers leave no trace: nobody waits for them, and they keep no game open.
	if path == "/s" && get("t") == watchToken {
		return s.state(r, nil, get("v")), nil
	}
	p := r.byToken(get("t"))
	if p == nil {
		return "", gameError("YOU ARE NOT IN THIS GAME")
	}
	now := s.now()
	p.seen, r.lastHuman = now, now
	if p.away {
		p.away = false
		r.pickHost()
		r.bump()
	}
	if path == "/s" {
		return s.state(r, p, get("v")), nil
	}
	return s.act(r, p, get("k"), get("q"), get("x"))
}

func (s *server) ServeHTTP(w http.ResponseWriter, req *http.Request) {
	switch req.URL.Path {
	case "/":
		s.servePage(w)
		return
	case "/logo.png":
		w.Header().Set("Content-Type", "image/png")
		w.Header().Set("Cache-Control", "max-age=86400")
		w.Write(logo)
		return
	}
	w.Header().Set("Content-Type", "text/plain; charset=us-ascii")
	w.Header().Set("Cache-Control", "no-store")
	switch req.URL.Path {
	case "/l", "/n", "/j", "/s", "/a", "/t":
	default:
		http.NotFound(w, req)
		return
	}
	// Errors for the player are 200s: some firmware hides other bodies.
	reply, err := s.handle(req.URL.Path, req.URL.Query().Get)
	if err != nil {
		reply = "E" + err.Error() + "\n.\n"
	}
	w.Header().Set("Content-Length", strconv.Itoa(len(reply)))
	fmt.Fprint(w, reply)
}

func main() {
	addr := flag.String("addr", ":8080", "address to listen on")
	file := flag.String("questions", "", "question file to use instead of the built-in one")
	scores := flag.String("scores", "", "file to keep the leaderboard in; without one it is lost at the end")
	public := flag.String("lobby", "", "list this server in the FujiNet game lobby, under this public address (http://...)")
	name := flag.String("lobby-name", "Main Server", "this server's name in the lobby")
	flag.Parse()

	data := builtinQuestions
	if *file != "" {
		var err error
		if data, err = os.ReadFile(*file); err != nil {
			log.Fatal(err)
		}
	}
	qs, err := loadQuestions(data)
	if err != nil {
		log.Fatalf("questions: %v", err)
	}

	s := newServer(qs)
	if s.board, err = loadBoard(*scores); err != nil {
		log.Fatalf("scores: %v", err)
	}
	var l *lobby
	if *public != "" {
		if l, err = newLobby(lobbyEndpoint, *public, *name, s.players); err != nil {
			log.Fatalf("lobby: %v", err)
		}
	}
	go func() {
		for range time.Tick(250 * time.Millisecond) {
			s.tick()
		}
	}()
	h := &http.Server{
		Handler:     s,
		ReadTimeout: 10 * time.Second, WriteTimeout: 10 * time.Second, IdleTimeout: 30 * time.Second,
	}
	ln, err := net.Listen("tcp", *addr)
	if err != nil {
		log.Fatal(err)
	}
	log.Printf("Bluffer Overflow: %d questions, listening on %s", len(qs), *addr)
	go func() { log.Fatal(h.Serve(ln)) }()

	ctx, stop := signal.NotifyContext(context.Background(), os.Interrupt, syscall.SIGTERM)
	defer stop()
	if l != nil {
		l.run(ctx)
	}
	<-ctx.Done()
}
