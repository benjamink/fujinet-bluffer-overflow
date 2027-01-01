package main

import (
	"fmt"
	"net/http/httptest"
	"net/url"
	"strings"
	"testing"
	"time"
)

// The smallest REPLY_SIZE of the C clients (src/bluffer.h)
const clientBuffer = 904

type rig struct {
	t *testing.T
	s *server
	c time.Time
}

func newRig(t *testing.T) *rig {
	t.Helper()
	qs, err := loadQuestions(builtinQuestions)
	if err != nil {
		t.Fatal(err)
	}
	g := &rig{t: t, s: newServer(qs), c: time.Unix(1000, 0)}
	g.s.now = func() time.Time { return g.c }
	return g
}

func (g *rig) get(path string, args ...string) string {
	g.t.Helper()
	q := url.Values{}
	for i := 0; i < len(args); i += 2 {
		q.Set(args[i], args[i+1])
	}
	w := httptest.NewRecorder()
	g.s.ServeHTTP(w, httptest.NewRequest("GET", path+"?"+q.Encode(), nil))
	b := w.Body.String()
	if !strings.HasSuffix(b, "\n.\n") && b != ".\n" {
		g.t.Fatalf("%s: unterminated reply %q", path, b)
	}
	if len(b) >= clientBuffer {
		g.t.Fatalf("%s: reply of %d bytes does not fit a client", path, len(b))
	}
	return b
}

type seat struct{ code, token string }

func (g *rig) seat(reply string) seat {
	g.t.Helper()
	f := strings.Split(strings.TrimPrefix(strings.SplitN(reply, "\n", 2)[0], "J"), "|")
	if reply[0] != 'J' || len(f) != 3 {
		g.t.Fatalf("not seated: %q", reply)
	}
	return seat{f[0], f[1]}
}

func (g *rig) act(p seat, kind, arg string) string {
	g.t.Helper()
	return g.get("/a", "r", p.code, "t", p.token, "k", kind, "q", fmt.Sprint(g.room(p).number), "x", arg)
}

func (g *rig) state(p seat) string { g.t.Helper(); return g.get("/s", "r", p.code, "t", p.token) }
func (g *rig) room(p seat) *room   { return g.s.rooms[p.code] }

func (g *rig) pass(d time.Duration, alive ...seat) {
	for ; d > 0; d -= time.Second {
		g.c = g.c.Add(time.Second)
		for _, p := range alive {
			g.state(p)
		}
		g.s.tick()
	}
}

func (g *rig) two() (seat, seat) {
	a := g.seat(g.get("/n", "n", "Ann"))
	return a, g.seat(g.get("/j", "r", strings.ToLower(a.code), "n", "Bob"))
}

func (g *rig) writing() (a, b seat, r *room) {
	g.t.Helper()
	a, b = g.two()
	g.act(a, "S", "")
	r = g.room(a)
	g.act(a, "C", "0")
	if r.phase != phWrite {
		g.t.Fatalf("phase %c after the pick", r.phase)
	}
	return
}

func (g *rig) option(r *room, want func(*option) bool) string {
	for i, o := range r.options {
		if want(o) {
			return fmt.Sprint(i)
		}
	}
	g.t.Fatal("no such option")
	return ""
}

func expect(t *testing.T, got, prefix string) {
	t.Helper()
	if !strings.HasPrefix(got, prefix) {
		t.Fatalf("got %q, want %q...", got, prefix)
	}
}

func TestScoring(t *testing.T) {
	g := newRig(t)
	a, b, r := g.writing()
	expect(t, g.act(a, "L", r.q.Answer), "ETHAT'S THE TRUTH")
	expect(t, g.act(a, "L", "the "+strings.ToLower(r.q.Answer)), "ETHAT'S THE TRUTH")
	expect(t, g.act(a, "L", " ?! "), "ETYPE")
	expect(t, g.act(a, "L", "zebra|\x01 crossing"), "K")
	expect(t, g.act(b, "L", "quux"), "K")
	if r.phase != phVote || len(r.options) != minOptions {
		t.Fatalf("phase %c with %d options", r.phase, len(r.options))
	}
	own := func(slot string) string {
		return g.option(r, func(o *option) bool { return slots(o.authors) == slot })
	}
	expect(t, g.act(a, "V", own("0")), "ETHAT'S YOUR OWN LIE")
	expect(t, g.act(a, "V", "99"), "ENO SUCH")
	expect(t, g.act(a, "V", "x"), "ENO SUCH")
	expect(t, g.act(a, "V", g.option(r, func(o *option) bool { return o.truth })), "K")
	expect(t, g.act(b, "V", own("0")), "K")
	if r.phase != phReveal || len(r.reveals) != 2 {
		t.Fatalf("phase %c with %d reveals", r.phase, len(r.reveals))
	}
	if st := g.state(b); !strings.Contains(st, "RL|500|ZEBRA CROSSING|0|1\n") || strings.Contains(st, "|1500|") {
		t.Fatalf("reveal: %q", st)
	}
	g.pass(revealTime, a, b)
	if st := g.state(b); !strings.Contains(st, "RT|1000|"+r.q.Answer+"||0\n") {
		t.Fatalf("truth: %q", st)
	}
	g.pass(revealTime, a, b)
	if st := g.state(b); !strings.Contains(st, "U0|ANN|1500|1500|H") {
		t.Fatalf("scores: %q", st)
	}
}

func TestSuggestionEarnsHalfAndSameLiesMerge(t *testing.T) {
	g := newRig(t)
	a := g.seat(g.get("/n", "n", "ann"))
	b := g.seat(g.get("/j", "r", a.code, "n", "bob"))
	c := g.seat(g.get("/j", "r", a.code, "n", "cat"))
	g.act(a, "S", "")
	r := g.room(a)
	g.act(a, "C", "1")
	lie := strings.TrimSuffix(strings.TrimPrefix(g.act(a, "H", ""), "H"), "\n.\n")
	if again := g.act(a, "H", ""); !strings.HasPrefix(again, "H"+lie) {
		t.Fatalf("suggestion changed: %q", again)
	}
	g.act(a, "L", lie)
	g.act(b, "L", "the "+lie)
	g.act(c, "L", "something else")
	both := g.option(r, func(o *option) bool { return len(o.authors) == 2 })
	expect(t, g.act(b, "V", both), "ETHAT'S YOUR OWN LIE")
	g.act(c, "V", both)
	truth := g.option(r, func(o *option) bool { return o.truth })
	g.act(a, "V", truth)
	g.act(b, "V", truth)
	if x, y := r.players[0].delta, r.players[1].delta; x != 1250 || y != 1500 {
		t.Fatalf("deltas %d and %d", x, y)
	}
}

func TestWholeGameWithBots(t *testing.T) {
	g := newRig(t)
	a := g.seat(g.get("/n", "n", "WWWWWWWWWWWW"))
	expect(t, g.act(a, "S", ""), "EADD A PLAYER")
	for range maxPlayers - 1 {
		expect(t, g.act(a, "B", ""), "K")
	}
	expect(t, g.act(a, "B", ""), "ETHE GAME IS FULL")
	expect(t, g.act(a, "S", ""), "K")
	r := g.room(a)
	asked := map[string]bool{}
	for i := 0; r.phase != phFinal; i++ {
		if i > 3600 {
			t.Fatalf("stuck in phase %c, question %d", r.phase, r.number)
		}
		if r.phase == phWrite {
			g.act(a, "L", strings.Repeat("W", maxAnswer))
			asked[r.q.Text] = true
		}
		g.pass(time.Second, a)
	}
	if len(asked) != numQuestions {
		t.Fatalf("%d different questions", len(asked))
	}
	expect(t, g.act(a, "P", ""), "K")
	if r.phase != phLobby || len(r.players) != maxPlayers {
		t.Fatalf("phase %c, %d players", r.phase, len(r.players))
	}
}

func TestUnchangedStateIsShort(t *testing.T) {
	g := newRig(t)
	a, _, r := g.writing()
	g.c = g.c.Add(1500 * time.Millisecond)
	if got := g.get("/s", "r", a.code, "t", a.token, "v", fmt.Sprint(r.version)); got != "=89\n.\n" {
		t.Fatalf("got %q", got)
	}
}

func TestLateAndRepeatedRequests(t *testing.T) {
	g := newRig(t)
	a, b, r := g.writing()
	expect(t, g.act(a, "L", "one"), "K")
	expect(t, g.act(a, "L", "two"), "K")
	if r.players[0].lie != "ONE" {
		t.Fatalf("lie replaced by %q", r.players[0].lie)
	}
	expect(t, g.get("/a", "r", b.code, "t", b.token, "k", "L", "q", "7", "x", "late"), "ETOO LATE")
	g.act(b, "L", "three")
	expect(t, g.act(b, "L", "four"), "ETOO LATE")
	expect(t, g.act(b, "Z", ""), "EUNKNOWN")
	expect(t, g.get("/s", "r", a.code, "t", ""), "EYOU ARE NOT")
	expect(t, g.get("/s", "r", "nope", "t", a.token), "ENO GAME")
}

func TestAwayPlayerDoesNotHoldUpTheGame(t *testing.T) {
	g := newRig(t)
	a, b, r := g.writing()
	g.act(b, "L", "lie")
	g.pass(awayAfter+2*time.Second, b)
	if r.phase != phVote {
		t.Fatalf("phase %c", r.phase)
	}
	if r.host.name != "BOB" {
		t.Fatalf("host is %s", r.host.name)
	}
	// Ann's machine comes back after a reset: same seat, new token.
	a2 := g.seat(g.get("/j", "r", a.code, "n", "ann"))
	expect(t, g.state(a), "EYOU ARE NOT")
	if st := g.state(a2); !strings.Contains(st, "\nM0\n") {
		t.Fatalf("state %q", st)
	}
	expect(t, g.get("/j", "r", a.code, "n", "bob"), "ETHAT NAME IS TAKEN")
	expect(t, g.get("/j", "r", a.code, "n", "new"), "ETHAT GAME HAS")
}

func TestLeaving(t *testing.T) {
	g := newRig(t)
	a, b := g.two()
	if l := g.get("/l"); !strings.HasPrefix(l, "L"+a.code+"|2|8|ANN\n") {
		t.Fatalf("list %q", l)
	}
	g.pass(awayAfter + 2*time.Second)
	if l := g.get("/l"); l != ".\n" {
		t.Fatalf("a deserted game is listed: %q", l)
	}
	g.state(a)
	g.state(b)
	g.act(a, "Q", "")
	if r := g.room(b); r.host == nil || r.host.name != "BOB" || len(r.players) != 1 {
		t.Fatal("the host did not pass on")
	}
	g.act(b, "Q", "")
	g.s.tick()
	if len(g.s.rooms) != 0 || g.get("/l") != ".\n" {
		t.Fatal("the empty room was kept")
	}

	// The picker leaving must not strand the others.
	a, b = g.two()
	g.act(a, "S", "")
	g.act(a, "Q", "")
	if r := g.room(b); r.phase != phWrite {
		t.Fatalf("phase %c", r.phase)
	}
	g.pass(roomIdleTime + time.Second)
	if len(g.s.rooms) != 0 {
		t.Fatal("the idle room was kept")
	}
}

func TestWatching(t *testing.T) {
	g := newRig(t)
	a, b := g.two()
	w := seat{a.code, watchToken}
	if st := g.state(w); !strings.Contains(st, "\nPL\n") || !strings.Contains(st, "\nM8\n") {
		t.Fatalf("lobby: %q", st)
	}
	g.act(a, "S", "")
	r := g.room(a)
	if l := g.get("/l"); l != ".\n" {
		t.Fatalf("a running game can be joined: %q", l)
	}
	if l := g.get("/l", "w", "1"); !strings.HasPrefix(l, "L"+a.code+"|2|8|ANN\n") {
		t.Fatalf("a running game cannot be watched: %q", l)
	}
	g.act(a, "C", "0")
	g.act(a, "L", "aaa")
	if st := g.state(w); strings.Contains(st, "AAA") || !strings.Contains(st, "\nX"+r.q.Text) {
		t.Fatalf("writing: %q", st)
	}
	g.act(b, "L", "bbb")
	if st := g.state(w); r.phase != phVote || !strings.Contains(st, "\nO|AAA\n") || strings.Contains(st, "\nOY") {
		t.Fatalf("voting: %q", st)
	}
	if st := g.get("/s", "r", w.code, "t", w.token, "v", fmt.Sprint(r.version)); st[0] != '=' {
		t.Fatalf("unchanged: %q", st)
	}
	for _, kind := range []string{"S", "B", "K", "C", "L", "H", "V", "P", "Q"} {
		expect(t, g.act(w, kind, "0"), "EYOU ARE NOT")
	}
	g.pass(voteTime+time.Second, a, b, w)
	if st := g.state(w); r.phase != phReveal || !strings.Contains(st, "\nRT|") {
		t.Fatalf("reveal: %q", st)
	}
	if len(r.players) != 2 {
		t.Fatalf("%d players", len(r.players))
	}
	// Watchers alone do not keep a game alive.
	g.pass(roomIdleTime-time.Minute, w)
	if g.s.rooms[w.code] == nil {
		t.Fatal("closed too early")
	}
	for range 120 {
		g.c = g.c.Add(time.Second)
		g.s.tick()
	}
	expect(t, g.state(w), "ENO GAME")
}

// The longest state there can be: a full table, the longest names, lies and
// scores, and the longest question of all.
func TestLongestReplyFitsSmallClients(t *testing.T) {
	g := newRig(t)
	a, _ := g.two()
	r := g.room(a)
	lie := func(i int) string { return strings.Repeat("W", maxAnswer-1) + string(rune('A'+i)) }
	r.players = nil
	r.options = nil
	for i := range maxPlayers {
		p := &player{slot: i, name: strings.Repeat("W", maxName), token: "x", score: 99999, delta: 99999, lie: lie(i), done: true, away: true}
		r.players = append(r.players, p)
		r.options = append(r.options, &option{text: p.lie, authors: []*player{p}, pickers: r.players})
	}
	r.options = append(r.options, &option{text: strings.Repeat("W", maxAnswer), truth: true, pickers: r.players})
	r.reveals = r.options
	r.host, r.picker, r.number, r.version = r.players[0], r.players[0], numQuestions, 9999
	longest := 0
	for _, q := range g.s.questions {
		r.q = q
		r.categories = []question{q, q, q, q}
		for _, ph := range []phase{phLobby, phPick, phWrite, phVote, phReveal, phScores, phFinal} {
			r.phase = ph
			longest = max(longest, len(r.state(r.players[0], g.c)))
		}
	}
	t.Logf("%d bytes", longest)
	if longest >= clientBuffer {
		t.Fatalf("a state of %d bytes does not fit a client", longest)
	}
}
