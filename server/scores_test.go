package main

import (
	"net/http/httptest"
	"os"
	"path/filepath"
	"strings"
	"testing"
	"time"
)

func (g *rig) playToEnd(a seat, alive ...seat) {
	g.t.Helper()
	g.act(a, "S", "")
	for r := g.room(a); r.phase != phFinal; {
		if g.pass(time.Second, alive...); g.c.Sub(time.Unix(1000, 0)) > 5*time.Hour {
			g.t.Fatal("the game does not end")
		}
	}
}

func TestLeaderboard(t *testing.T) {
	path := filepath.Join(t.TempDir(), "scores.json")
	g := newRig(t)
	var err error
	if g.s.board, err = loadBoard(path); err != nil {
		t.Fatal(err)
	}
	if got := g.get("/t", "n", "ann"); got != "V0\nPH\nT0\nM8\n.\n" {
		t.Fatalf("empty board: %q", got)
	}
	a, b := g.two()
	quitter := g.seat(g.get("/j", "r", a.code, "n", "cat"))
	g.act(a, "B", "")
	r := g.room(a)
	g.act(a, "S", "")
	g.act(quitter, "Q", "")
	r.number = numQuestions
	g.act(a, "C", "0")
	g.act(b, "C", "0")
	g.act(a, "L", "aaa")
	g.act(b, "L", "bbb")
	for r.phase != phVote {
		g.pass(time.Second, a, b)
	}
	truth := g.option(r, func(o *option) bool { return o.truth })
	g.act(a, "V", truth)
	g.act(b, "V", g.option(r, func(o *option) bool { return slots(o.authors) == "0" }))
	for r.phase != phFinal {
		g.pass(time.Second, a, b)
	}
	g.pass(3*time.Second, a, b) // the final screen must not count twice

	if n := len(g.s.board.records); n != 2 {
		t.Fatalf("%d records", n)
	}
	ann := g.s.board.records[0]
	if ann.Name != "ANN" || ann.Best != r.players[0].score || ann.Best < 4500 || ann.Wins != 1 || ann.Games != 1 {
		t.Fatalf("%+v", ann)
	}
	got := g.get("/t", "n", "bob")
	if !strings.Contains(got, "\nM1\nU0|ANN|") || !strings.Contains(got, "\nU1|BOB|") {
		t.Fatalf("board: %q", got)
	}

	// A worse game later counts, but does not replace the best.
	best := ann.Best
	g.act(a, "P", "")
	g.playToEnd(a, a, b)
	if ann.Games != 2 || ann.Best != max(best, r.players[0].score) {
		t.Fatalf("after the second game: %+v", ann)
	}

	// It survives a restart.
	again, err := loadBoard(path)
	if err != nil || len(again.records) != 2 || *again.records[0] != *g.s.board.records[0] {
		t.Fatalf("reloaded %v, %v", again, err)
	}
	if files, _ := os.ReadDir(filepath.Dir(path)); len(files) != 1 {
		t.Fatalf("left behind: %v", files)
	}
}

func TestBoardIsLimited(t *testing.T) {
	b := &board{}
	for i := range maxRecords + 5 {
		b.add([]*player{{name: strings.Repeat("W", 1+i%maxName) + string(rune('A'+i/maxName%26)) + string(rune('A'+i/maxName/26)), token: "x", score: i}})
	}
	if len(b.records) != maxRecords || b.records[0].Best != maxRecords+4 {
		t.Fatalf("%d records, best %d", len(b.records), b.records[0].Best)
	}
	if n := strings.Count(b.state(""), "\nU"); n != maxPlayers {
		t.Fatalf("%d lines for a client", n)
	}
}

func TestBadScoresFile(t *testing.T) {
	path := filepath.Join(t.TempDir(), "scores.json")
	os.WriteFile(path, []byte("not json"), 0o600)
	if _, err := loadBoard(path); err == nil {
		t.Fatal("accepted, and would be overwritten")
	}
	if _, err := loadBoard(filepath.Join(path, "x")); err == nil {
		t.Fatal("a file that cannot be written was accepted")
	}
}

func TestPage(t *testing.T) {
	g := newRig(t)
	g.two()
	show := func(path string) (string, string) {
		w := httptest.NewRecorder()
		g.s.ServeHTTP(w, httptest.NewRequest("GET", path, nil))
		return w.Body.String(), w.Header().Get("Content-Type")
	}
	if body, kind := show("/"); !strings.Contains(body, "Nobody has finished") || !strings.Contains(body, "One game is open") || !strings.HasPrefix(kind, "text/html") {
		t.Fatalf("%s: %s", kind, body)
	}
	g.s.board.add([]*player{{name: "<B>X", token: "x", score: 700}})
	if body, _ := show("/"); strings.Contains(body, "<B>X") || !strings.Contains(body, "&lt;B&gt;X</td><td>700</td><td>1</td><td>1</td>") {
		t.Fatalf("page: %s", body)
	}
	if body, kind := show("/logo.png"); kind != "image/png" || !strings.HasPrefix(body, "\x89PNG") {
		t.Fatalf("logo: %s", kind)
	}
}
