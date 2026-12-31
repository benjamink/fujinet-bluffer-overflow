package main

import (
	_ "embed"
	"encoding/json"
	"fmt"
	"strings"
)

// Limits the clients' screens and buffers are built for.
const (
	maxQuestion = 150
	maxAnswer   = 28
	maxCategory = 24
	maxName     = 10
	minDecoys   = 5
)

//go:embed questions.json
var builtinQuestions []byte

type question struct {
	Category string   `json:"c"`
	Text     string   `json:"q"`
	Answer   string   `json:"a"`
	Alt      []string `json:"alt"`
	Decoys   []string `json:"d"`
}

func loadQuestions(data []byte) ([]question, error) {
	var qs []question
	if err := json.Unmarshal(data, &qs); err != nil {
		return nil, err
	}
	if len(qs) < numQuestions+numCategories {
		return nil, fmt.Errorf("%d questions; at least %d are needed", len(qs), numQuestions+numCategories)
	}
	for i := range qs {
		if err := qs[i].check(); err != nil {
			return nil, fmt.Errorf("question %d (%q): %w", i+1, qs[i].Text, err)
		}
	}
	return qs, nil
}

func (q *question) check() error {
	switch {
	case len(q.Text) == 0 || len(q.Text) > maxQuestion || clean(q.Text, maxQuestion) != q.Text:
		return fmt.Errorf("text must be 1 to %d printable ASCII characters without '|'", maxQuestion)
	case strings.Count(q.Text, "____") != 1:
		return fmt.Errorf("text needs exactly one ____ blank")
	case len(q.Category) == 0 || clean(q.Category, maxCategory) != q.Category:
		return fmt.Errorf("bad category %q", q.Category)
	case len(q.Decoys) < minDecoys:
		return fmt.Errorf("at least %d decoys are needed", minDecoys)
	}
	seen := map[string]bool{}
	for _, s := range append([]string{q.Answer}, q.Decoys...) {
		if s == "" || cleanAnswer(s) != s {
			return fmt.Errorf("bad answer or decoy %q", s)
		}
		if seen[normalize(s)] {
			return fmt.Errorf("duplicate answer or decoy %q", s)
		}
		seen[normalize(s)] = true
	}
	for _, d := range q.Decoys {
		if q.isTruth(d) {
			return fmt.Errorf("decoy %q is the truth", d)
		}
	}
	return nil
}

func (q *question) isTruth(s string) bool {
	n := normalize(s)
	if n == normalize(q.Answer) {
		return true
	}
	for _, a := range q.Alt {
		if n == normalize(a) {
			return true
		}
	}
	return false
}

// clean keeps what every client can display and the protocol can carry:
// printable ASCII without the field separator, single spaces, limited length.
func clean(s string, max int) string {
	s = strings.Map(func(r rune) rune {
		if r < ' ' || r > '~' || r == '|' {
			return -1
		}
		return r
	}, s)
	s = strings.Join(strings.Fields(s), " ")
	if len(s) > max {
		s = strings.TrimSpace(s[:max])
	}
	return s
}

// cleanAnswer also uppercases, so typing style does not give the author away.
func cleanAnswer(s string) string { return strings.ToUpper(clean(s, maxAnswer)) }

// normalize reduces an answer to what matters when comparing two of them.
func normalize(s string) string {
	words := strings.Fields(strings.ToUpper(s))
	if len(words) > 1 && (words[0] == "A" || words[0] == "AN" || words[0] == "THE") {
		words = words[1:]
	}
	return strings.Map(func(r rune) rune {
		if r >= 'A' && r <= 'Z' || r >= '0' && r <= '9' {
			return r
		}
		return -1
	}, strings.Join(words, ""))
}
