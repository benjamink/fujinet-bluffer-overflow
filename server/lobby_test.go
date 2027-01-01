package main

import (
	"context"
	"encoding/json"
	"net/http"
	"net/http/httptest"
	"strings"
	"testing"
	"time"
)

// fakeLobby keeps what it is sent, and refuses it when status is not 201.
type fakeLobby struct {
	*httptest.Server
	status int
	got    []lobbyEntry
}

func newFakeLobby(t *testing.T) *fakeLobby {
	f := &fakeLobby{status: http.StatusCreated}
	f.Server = httptest.NewServer(http.HandlerFunc(func(w http.ResponseWriter, req *http.Request) {
		var e lobbyEntry
		if req.Method != "POST" || req.Header.Get("Content-Type") != "application/json" {
			t.Errorf("%s with %q", req.Method, req.Header.Get("Content-Type"))
		}
		if err := json.NewDecoder(req.Body).Decode(&e); err != nil {
			t.Error(err)
		}
		f.got = append(f.got, e)
		w.WriteHeader(f.status)
	}))
	t.Cleanup(f.Close)
	return f
}

func TestLobbyEntryFitsTheLobby(t *testing.T) {
	f := newFakeLobby(t)
	l, err := newLobby(f.URL, "http://bluffer-overflow.skdev.org/", "Main Server", func() int { return 150 })
	if err != nil {
		t.Fatal(err)
	}
	l.update(time.Unix(1000, 0))
	if len(f.got) != 1 {
		t.Fatalf("%d posts", len(f.got))
	}
	e := f.got[0]
	if e.Serverurl != "http://bluffer-overflow.skdev.org" || e.Status != "online" || e.Appkey != 49 {
		t.Errorf("%+v", e)
	}
	if len(e.Game) < 2 || len(e.Game) > 16 || len(e.Region) > 2 || e.Curplayers > e.Maxplayers {
		t.Errorf("the lobby refuses %+v", e)
	}
	if len(e.Clients) != 5 {
		t.Errorf("%d clients", len(e.Clients))
	}
	for _, c := range e.Clients {
		if len(c.URL) > 64 || !strings.HasPrefix(c.URL, "tnfs://") {
			t.Errorf("%s: %s", c.Platform, c.URL)
		}
	}
}

func TestLobbyUpdates(t *testing.T) {
	f := newFakeLobby(t)
	players := 0
	l, err := newLobby(f.URL, "http://example.com", "Test", func() int { return players })
	if err != nil {
		t.Fatal(err)
	}
	now := time.Unix(1000, 0)
	step := func(what string, d time.Duration, posts int) {
		t.Helper()
		now = now.Add(d)
		l.update(now)
		if len(f.got) != posts {
			t.Fatalf("%s: %d posts, want %d", what, len(f.got), posts)
		}
	}
	step("start", 0, 1)
	step("nothing new", lobbyCheck, 1)
	players = 3
	step("players", lobbyCheck, 2)
	if f.got[1].Curplayers != 3 {
		t.Fatalf("%+v", f.got[1])
	}
	step("refresh", lobbyRefresh, 3)

	f.status = http.StatusBadRequest
	players = 4
	step("refused", lobbyCheck, 4)
	step("not again at once", lobbyCheck, 4)
	f.status = http.StatusCreated
	step("retry", lobbyRetry, 5)
	if f.got[4].Curplayers != 4 {
		t.Fatalf("%+v", f.got[4])
	}

	ctx, cancel := context.WithCancel(context.Background())
	cancel()
	l.run(ctx)
	if e := f.got[len(f.got)-1]; e.Status != "offline" || e.Curplayers != 0 {
		t.Fatalf("at the end: %+v", e)
	}
}

func TestLobbyRefusesWhatClientsCannotUse(t *testing.T) {
	for _, c := range []struct{ public, name string }{
		{"bluffer.example.com", "Test"},
		{"tcp://example.com", "Test"},
		{"http://example.com/?table=1", "Test"},
		{"http://" + strings.Repeat("x", 40), "Test"},
		{"http://example.com", ""},
		{"http://example.com", strings.Repeat("x", 33)},
		{"http://example.com", "Café"},
	} {
		if _, err := newLobby("", c.public, c.name, nil); err == nil {
			t.Errorf("accepted %q, %q", c.public, c.name)
		}
	}
}

func TestPlayersCountsPeople(t *testing.T) {
	g := newRig(t)
	amy := g.seat(g.get("/n", "n", "AMY"))
	g.seat(g.get("/j", "r", amy.code, "n", "BOB"))
	g.seat(g.get("/n", "n", "CAT"))
	g.act(amy, "B", "")
	if n := g.s.players(); n != 3 {
		t.Errorf("%d players, want 3 without the bot", n)
	}
	g.pass(awayAfter+5*time.Second, amy)
	if n := g.s.players(); n != 1 {
		t.Errorf("%d players, want only the one still there", n)
	}
}
