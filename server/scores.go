package main

import (
	"cmp"
	_ "embed"
	"encoding/json"
	"errors"
	"fmt"
	"html/template"
	"io/fs"
	"log"
	"net/http"
	"os"
	"path/filepath"
	"slices"
	"strings"
)

const (
	maxRecords = 1000 // the lowest are dropped
	pageLines  = 50
)

// record is what one name has done in all the games it has finished.
type record struct {
	Name  string `json:"name"`
	Best  int    `json:"best"` // points in one game
	Wins  int    `json:"wins"`
	Games int    `json:"games"`
}

// board is the leaderboard, best game first. Names are not protected: whoever
// plays as AMY plays for AMY.
type board struct {
	path    string // empty: only in memory
	records []*record
}

func loadBoard(path string) (*board, error) {
	b := &board{path: path}
	if path == "" {
		return b, nil
	}
	data, err := os.ReadFile(path)
	if errors.Is(err, fs.ErrNotExist) {
		return b, b.save() // better to fail now than after the first game
	}
	if err != nil {
		return nil, err
	}
	if err := json.Unmarshal(data, &b.records); err != nil {
		return nil, fmt.Errorf("%s: %w", path, err)
	}
	b.sort()
	return b, nil
}

func (b *board) sort() {
	slices.SortStableFunc(b.records, func(x, y *record) int {
		return cmp.Or(cmp.Compare(y.Best, x.Best), cmp.Compare(y.Wins, x.Wins), cmp.Compare(x.Name, y.Name))
	})
}

func (b *board) save() error {
	if b.path == "" {
		return nil
	}
	data, err := json.MarshalIndent(b.records, "", " ")
	if err != nil {
		return err
	}
	f, err := os.CreateTemp(filepath.Dir(b.path), ".scores-*")
	if err != nil {
		return err
	}
	_, err = f.Write(append(data, '\n'))
	err = errors.Join(err, f.Sync(), f.Close())
	if err == nil {
		err = os.Rename(f.Name(), b.path)
	}
	if err != nil {
		os.Remove(f.Name())
	}
	return err
}

// add counts a finished game for the people who were there at its end.
func (b *board) add(players []*player) {
	top := 0
	for _, p := range players {
		top = max(top, p.score)
	}
	added := false
	for _, p := range players {
		if p.bot() || !p.active() {
			continue
		}
		i := slices.IndexFunc(b.records, func(r *record) bool { return r.Name == p.name })
		if i < 0 {
			i = len(b.records)
			b.records = append(b.records, &record{Name: p.name})
		}
		r := b.records[i]
		r.Games++
		r.Best = max(r.Best, p.score)
		if p.score == top && top > 0 {
			r.Wins++
		}
		added = true
	}
	if !added {
		return
	}
	b.sort()
	b.records = b.records[:min(len(b.records), maxRecords)]
	if err := b.save(); err != nil {
		log.Printf("scores: %v", err)
	}
}

func (b *board) top(n int) []*record { return b.records[:min(len(b.records), n)] }

// state is the top of the board in the form of a game's state, so that clients
// can show it as they show scores. me is the name of the one who asks.
func (b *board) state(me string) string {
	slot := maxPlayers
	var s strings.Builder
	for i, r := range b.top(maxPlayers) {
		if r.Name == me {
			slot = i
		}
		fmt.Fprintf(&s, "U%d|%s|%d|0|\n", i, r.Name, r.Best)
	}
	return fmt.Sprintf("V0\nPH\nT0\nM%d\n%s.\n", slot, s.String())
}

//go:embed page.html
var pageHTML string

//go:embed logo.png
var logo []byte

var page = template.Must(template.New("page").Funcs(template.FuncMap{
	"inc": func(i int) int { return i + 1 },
}).Parse(pageHTML))

func (s *server) servePage(w http.ResponseWriter) {
	s.mu.Lock()
	var data struct {
		Records []record
		Games   int
	}
	for _, r := range s.board.top(pageLines) {
		data.Records = append(data.Records, *r)
	}
	for _, r := range s.rooms {
		if r.host != nil && r.host.active() {
			data.Games++
		}
	}
	s.mu.Unlock()
	w.Header().Set("Content-Type", "text/html; charset=utf-8")
	if err := page.Execute(w, data); err != nil {
		log.Printf("page: %v", err)
	}
}
