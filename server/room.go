package main

import (
	"fmt"
	"math/rand/v2"
	"sort"
	"strings"
	"time"
)

const (
	maxPlayers    = 8
	numCategories = 4
	numQuestions  = 7 // three single, three double, one triple
	minOptions    = 5

	pickTime   = 25 * time.Second
	writeTime  = 90 * time.Second
	voteTime   = 45 * time.Second
	revealTime = 7 * time.Second
	scoreTime  = 9 * time.Second

	awayAfter    = 40 * time.Second // the game no longer waits for this player
	rejoinAfter  = 8 * time.Second  // the same name may take the seat back
	dropAfter    = 3 * time.Minute  // removed from a lobby
	roomIdleTime = 10 * time.Minute // no human has polled: the room is closed
)

type phase byte

const (
	phLobby  phase = 'L'
	phPick   phase = 'C'
	phWrite  phase = 'W'
	phVote   phase = 'V'
	phReveal phase = 'R'
	phScores phase = 'S'
	phFinal  phase = 'F'
)

var botNames = []string{"FLOPPY", "GURU", "SYNTAX", "KERNEL", "PIXEL", "GLITCH", "TURBO"}

type player struct {
	slot      int
	name      string
	token     string // empty for a bot
	gone      bool   // left during a game
	away      bool
	seen      time.Time
	score     int
	delta     int
	done      bool
	lie       string
	suggested string
	vote      int       // option index, -1 for none
	botAt     time.Time // when a bot acts
}

func (p *player) bot() bool    { return p.token == "" }
func (p *player) active() bool { return !p.gone && !p.away }

type option struct {
	text    string
	truth   bool
	authors []*player // none for the truth and for the house's own lies
	pickers []*player
}

type room struct {
	code    string
	version int
	phase   phase
	ends    time.Time // zero when the phase has no limit
	players []*player
	host    *player
	picker  *player

	deck       []question // this game's shuffled questions
	number     int        // 1..numQuestions
	categories []question
	q          question
	options    []*option
	reveals    []*option
	step       int

	lastHuman time.Time
	finished  func([]*player) // called with the final scores
}

type gameError string

func (e gameError) Error() string { return string(e) }

func (r *room) bump() { r.version = r.version%9999 + 1 }

// multiplier is 1, 2 or 3 as the game goes on.
func (r *room) multiplier() int  { return (r.number-1)/3 + 1 }
func (r *room) truthPoints() int { return 1000 * r.multiplier() }
func (r *room) foolPoints() int  { return 500 * r.multiplier() }

func (r *room) byToken(token string) *player {
	for _, p := range r.players {
		if token != "" && p.token == token && !p.gone {
			return p
		}
	}
	return nil
}

func (r *room) freeSlot() int {
	for s := range maxPlayers {
		used := false
		for _, p := range r.players {
			used = used || p.slot == s
		}
		if !used {
			return s
		}
	}
	return -1
}

func (r *room) nameTaken(name string) bool {
	for _, p := range r.players {
		if p.name == name {
			return true
		}
	}
	return false
}

// join seats a player, or gives a seat back to one whose machine was reset.
func (r *room) join(name, token string, now time.Time) (*player, error) {
	for _, p := range r.players {
		if p.name != name {
			continue
		}
		if !p.bot() && now.Sub(p.seen) > rejoinAfter {
			p.token, p.seen, p.gone, p.away = token, now, false, false
			r.lastHuman = now
			r.pickHost()
			r.bump()
			return p, nil
		}
		return nil, gameError("THAT NAME IS TAKEN HERE")
	}
	if r.phase != phLobby {
		return nil, gameError("THAT GAME HAS STARTED. YOU CAN WATCH")
	}
	slot := r.freeSlot()
	if slot < 0 {
		return nil, gameError("THAT GAME IS FULL")
	}
	p := &player{slot: slot, name: name, token: token, seen: now, vote: -1}
	r.players = append(r.players, p)
	r.lastHuman = now
	r.pickHost()
	r.bump()
	return p, nil
}

func (r *room) remove(p *player) {
	for i, x := range r.players {
		if x == p {
			r.players = append(r.players[:i], r.players[i+1:]...)
			break
		}
	}
	if r.host == p {
		r.host = nil
	}
	r.pickHost()
	r.bump()
}

func (r *room) pickHost() {
	if r.host != nil && r.host.active() {
		return
	}
	for _, p := range r.players {
		if !p.bot() && p.active() {
			r.host = p
			return
		}
	}
}

func (r *room) leave(p *player, now time.Time) {
	if r.phase == phLobby || r.phase == phFinal {
		r.remove(p)
		return
	}
	p.gone = true
	r.pickHost()
	r.bump()
	r.advanceIfDone(now)
}

func (r *room) addBot() error {
	if r.phase != phLobby {
		return gameError("THE GAME HAS STARTED")
	}
	slot := r.freeSlot()
	if slot < 0 {
		return gameError("THE GAME IS FULL")
	}
	for _, i := range rand.Perm(len(botNames)) {
		if !r.nameTaken(botNames[i]) {
			r.players = append(r.players, &player{slot: slot, name: botNames[i], vote: -1})
			r.bump()
			return nil
		}
	}
	return gameError("NO MORE BOTS")
}

func (r *room) removeBot() error {
	if r.phase != phLobby {
		return gameError("THE GAME HAS STARTED")
	}
	for i := len(r.players) - 1; i >= 0; i-- {
		if r.players[i].bot() {
			r.remove(r.players[i])
			return nil
		}
	}
	return gameError("THERE ARE NO BOTS")
}

func (r *room) start(p *player, bank []question, now time.Time) error {
	if p != r.host {
		return gameError("ONLY THE HOST CAN START")
	}
	if r.phase != phLobby {
		return nil // a repeated request
	}
	if len(r.players) < 2 {
		return gameError("ADD A PLAYER OR A BOT FIRST")
	}
	r.deck = make([]question, len(bank))
	for i, j := range rand.Perm(len(bank)) {
		r.deck[i] = bank[j]
	}
	for _, x := range r.players {
		x.score, x.delta = 0, 0
	}
	r.number = 0
	r.picker = nil
	r.nextQuestion(now)
	return nil
}

func (r *room) enter(ph phase, limit time.Duration, now time.Time) {
	r.phase = ph
	r.ends = time.Time{}
	if limit > 0 {
		r.ends = now.Add(limit)
	}
	for _, p := range r.players {
		p.done = false
		p.botAt = now.Add(3*time.Second + time.Duration(rand.IntN(9000))*time.Millisecond)
	}
	r.bump()
}

func (r *room) nextQuestion(now time.Time) {
	if r.number == numQuestions {
		r.enter(phFinal, 0, now)
		if r.finished != nil {
			r.finished(r.players)
		}
		return
	}
	r.number++
	r.nextPicker()
	r.categories = r.categories[:0]
	seen := map[string]bool{}
	for _, q := range r.deck {
		if !seen[q.Category] && len(r.categories) < numCategories {
			seen[q.Category] = true
			r.categories = append(r.categories, q)
		}
	}
	r.enter(phPick, pickTime, now)
}

// nextPicker goes round the table, skipping empty chairs.
func (r *room) nextPicker() {
	start := 0
	for i, p := range r.players {
		if p == r.picker {
			start = i + 1
		}
	}
	for i := range r.players {
		if p := r.players[(start+i)%len(r.players)]; p.active() {
			r.picker = p
			return
		}
	}
}

func (r *room) pickCategory(i int, now time.Time) {
	r.q = r.categories[i]
	for j := range r.deck {
		if r.deck[j].Text == r.q.Text {
			r.deck = append(r.deck[:j], r.deck[j+1:]...)
			break
		}
	}
	for _, p := range r.players {
		p.lie, p.suggested, p.vote, p.delta = "", "", -1, 0
	}
	r.enter(phWrite, writeTime, now)
}

func (r *room) submitLie(p *player, text string, now time.Time) error {
	if p.done {
		return nil
	}
	text = cleanAnswer(text)
	if normalize(text) == "" {
		return gameError("TYPE A LIE FIRST")
	}
	if r.q.isTruth(text) {
		return gameError("THAT'S THE TRUTH! TELL A LIE")
	}
	p.lie, p.done = text, true
	r.bump()
	r.advanceIfDone(now)
	return nil
}

// unusedDecoy returns a stock lie nobody has written or been offered.
func (r *room) unusedDecoy() string {
	used := map[string]bool{}
	for _, p := range r.players {
		used[normalize(p.lie)], used[normalize(p.suggested)] = true, true
	}
	for _, i := range rand.Perm(len(r.q.Decoys)) {
		if d := r.q.Decoys[i]; !used[normalize(d)] {
			return d
		}
	}
	return r.q.Decoys[rand.IntN(len(r.q.Decoys))]
}

func (r *room) suggest(p *player) string {
	if p.suggested == "" {
		p.suggested = r.unusedDecoy()
	}
	return p.suggested
}

func (r *room) startVote(now time.Time) {
	r.options = []*option{{text: r.q.Answer, truth: true}}
	seen := map[string]*option{}
	for _, p := range r.players {
		if p.lie == "" {
			continue
		}
		n := normalize(p.lie)
		if o := seen[n]; o != nil {
			o.authors = append(o.authors, p)
			continue
		}
		o := &option{text: p.lie, authors: []*player{p}}
		seen[n] = o
		r.options = append(r.options, o)
	}
	for _, i := range rand.Perm(len(r.q.Decoys)) {
		d := r.q.Decoys[i]
		if len(r.options) < minOptions && seen[normalize(d)] == nil {
			seen[normalize(d)] = &option{}
			r.options = append(r.options, &option{text: d})
		}
	}
	rand.Shuffle(len(r.options), func(i, j int) { r.options[i], r.options[j] = r.options[j], r.options[i] })
	r.enter(phVote, voteTime, now)
}

func (o *option) wroteIt(p *player) bool {
	for _, a := range o.authors {
		if a == p {
			return true
		}
	}
	return false
}

func (r *room) submitVote(p *player, i int, now time.Time) error {
	if p.done {
		return nil
	}
	if i < 0 || i >= len(r.options) {
		return gameError("NO SUCH ANSWER")
	}
	if r.options[i].wroteIt(p) {
		return gameError("THAT'S YOUR OWN LIE!")
	}
	p.vote, p.done = i, true
	r.bump()
	r.advanceIfDone(now)
	return nil
}

func (r *room) startReveal(now time.Time) {
	r.reveals = r.reveals[:0]
	for i, o := range r.options {
		for _, p := range r.players {
			if p.vote == i {
				o.pickers = append(o.pickers, p)
			}
		}
		if !o.truth && len(o.pickers) > 0 {
			r.reveals = append(r.reveals, o)
		}
	}
	sort.SliceStable(r.reveals, func(i, j int) bool { return len(r.reveals[i].pickers) < len(r.reveals[j].pickers) })
	for _, o := range r.options {
		if o.truth {
			r.reveals = append(r.reveals, o)
			for _, p := range o.pickers {
				p.delta += r.truthPoints()
			}
		}
		for _, a := range o.authors {
			a.delta += len(o.pickers) * r.liePoints(a)
		}
	}
	r.step = 0
	r.enter(phReveal, revealTime, now)
}

// liePoints is what one fooled player is worth; a stock lie earns half.
func (r *room) liePoints(p *player) int {
	if p.suggested != "" && normalize(p.lie) == normalize(p.suggested) {
		return r.foolPoints() / 2
	}
	return r.foolPoints()
}

func (r *room) showScores(now time.Time) {
	for _, p := range r.players {
		p.score += p.delta
	}
	r.enter(phScores, scoreTime, now)
}

func (r *room) allDone() bool {
	for _, p := range r.players {
		if p.active() && !p.done {
			return false
		}
	}
	return true
}

func (r *room) advanceIfDone(now time.Time) {
	switch r.phase {
	case phPick:
		if !r.picker.active() {
			r.pickCategory(rand.IntN(len(r.categories)), now)
		}
	case phWrite:
		if r.allDone() {
			r.startVote(now)
		}
	case phVote:
		if r.allDone() {
			r.startReveal(now)
		}
	}
}

func (r *room) expire(now time.Time) {
	switch r.phase {
	case phPick:
		r.pickCategory(rand.IntN(len(r.categories)), now)
	case phWrite:
		r.startVote(now)
	case phVote:
		r.startReveal(now)
	case phReveal:
		if r.step++; r.step < len(r.reveals) {
			r.enter(phReveal, revealTime, now)
		} else {
			r.showScores(now)
		}
	case phScores:
		r.nextQuestion(now)
	}
}

func (r *room) runBots(now time.Time) {
	ph := r.phase
	for _, p := range r.players {
		if !p.bot() || p.done || now.Before(p.botAt) || r.phase != ph {
			continue
		}
		switch ph {
		case phPick:
			if p == r.picker {
				r.pickCategory(rand.IntN(len(r.categories)), now)
			}
		case phWrite:
			r.submitLie(p, r.unusedDecoy(), now)
		case phVote:
			i := rand.IntN(len(r.options))
			for r.options[i].wroteIt(p) {
				i = rand.IntN(len(r.options))
			}
			r.submitVote(p, i, now)
		}
	}
}

// tick moves the game on. It returns false when the room should be closed.
func (r *room) tick(now time.Time) bool {
	if now.Sub(r.lastHuman) > roomIdleTime {
		return false
	}
	for i := len(r.players) - 1; i >= 0; i-- {
		p := r.players[i]
		if p.bot() || p.gone {
			continue
		}
		idle := now.Sub(p.seen)
		if idle > dropAfter && r.phase == phLobby {
			r.remove(p)
		} else if idle > awayAfter && !p.away {
			p.away = true
			r.pickHost()
			r.bump()
			r.advanceIfDone(now)
		}
	}
	r.runBots(now)
	if !r.ends.IsZero() && !now.Before(r.ends) {
		r.expire(now)
	}
	for _, p := range r.players {
		if !p.bot() && !p.gone {
			return true
		}
	}
	return false
}

func (r *room) secondsLeft(now time.Time) int {
	if r.ends.IsZero() {
		return 0
	}
	return max(0, int((r.ends.Sub(now)+time.Second-1)/time.Second))
}

func slots(ps []*player) string {
	var b strings.Builder
	for _, p := range ps {
		fmt.Fprintf(&b, "%d", p.slot)
	}
	return b.String()
}

// state writes the whole picture as one player sees it, or a watcher, who is nil;
// PROTOCOL.md describes it.
func (r *room) state(me *player, now time.Time) string {
	if me == nil {
		me = &player{slot: maxPlayers}
	}
	var b strings.Builder
	fmt.Fprintf(&b, "V%d\nP%c\nT%d\nG%s\nM%d\n", r.version, r.phase, r.secondsLeft(now), r.code, me.slot)
	if r.phase != phLobby {
		fmt.Fprintf(&b, "Q%d|%d|%d|%d\n", r.number, numQuestions, r.truthPoints(), r.foolPoints())
	}

	order := append([]*player(nil), r.players...)
	if r.phase == phScores || r.phase == phFinal {
		sort.SliceStable(order, func(i, j int) bool { return order[i].score > order[j].score })
	} else {
		sort.Slice(order, func(i, j int) bool { return order[i].slot < order[j].slot })
	}
	for _, p := range order {
		flags := ""
		if p == r.host {
			flags += "H"
		}
		if p.bot() {
			flags += "B"
		}
		if p.done {
			flags += "D"
		}
		if !p.active() {
			flags += "X"
		}
		if r.phase == phPick && p == r.picker {
			flags += "K"
		}
		delta := 0
		if r.phase == phScores {
			delta = p.delta
		}
		fmt.Fprintf(&b, "U%d|%s|%d|%d|%s\n", p.slot, p.name, p.score, delta, flags)
	}

	switch r.phase {
	case phPick:
		for _, c := range r.categories {
			fmt.Fprintf(&b, "O|%s\n", c.Category)
		}
	case phWrite:
		fmt.Fprintf(&b, "X%s\nC%s\n", r.q.Text, r.q.Category)
		if me.done {
			fmt.Fprintf(&b, "A%s\n", me.lie)
		}
	case phVote:
		fmt.Fprintf(&b, "X%s\nC%s\n", r.q.Text, r.q.Category)
		for _, o := range r.options {
			mine := ""
			if o.wroteIt(me) {
				mine = "Y"
			}
			fmt.Fprintf(&b, "O%s|%s\n", mine, o.text)
		}
		if me.done {
			fmt.Fprintf(&b, "A%s\n", r.options[me.vote].text)
		}
	case phReveal:
		o := r.reveals[r.step]
		kind, points := "L", 0
		switch {
		case o.truth:
			kind, points = "T", r.truthPoints()
		case len(o.authors) == 0:
			kind = "D"
		default:
			points = len(o.pickers) * r.liePoints(o.authors[0])
		}
		fmt.Fprintf(&b, "X%s\nC%s\n", r.q.Text, r.q.Category)
		fmt.Fprintf(&b, "R%s|%d|%s|%s|%s\n", kind, points, o.text, slots(o.authors), slots(o.pickers))
	}
	b.WriteString(".\n")
	return b.String()
}
