package main

import (
	"bytes"
	"context"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"log"
	"net/http"
	"net/url"
	"strings"
	"time"
)

// The FujiNet game lobby: http://fujinet.online:8080/docs
const (
	lobbyEndpoint = "http://fujinet.online:8080/server"
	lobbyAppkey   = 0x31 // the same as in src/appkey/cfg.c
	lobbyMax      = 99   // what the lobby shows as room for players

	lobbyCheck   = 10 * time.Second // between looks at the number of players
	lobbyRefresh = 5 * time.Minute  // tell it again even if nothing has changed
	lobbyRetry   = time.Minute      // after a failure

	maxServerURL  = 40 // SERVER_LEN in src/bluffer.h
	maxServerName = 32
)

type lobbyClient struct {
	Platform string `json:"platform"`
	URL      string `json:"url"`
}

// The clients for the original firmware; they can play on any server.
var lobbyClients = []lobbyClient{
	{"atari", "tnfs://fujinet.skdev.org/atari/fujinet/bluffer.atr"},
	{"apple2", "tnfs://fujinet.skdev.org/apple/apple2/fujinet/bluffer.po"},
	{"c64", "tnfs://fujinet.skdev.org/commodore/fujinet/bluffer.d64"},
	{"coco", "tnfs://fujinet.skdev.org/coco/bluffer.dsk"},
	{"msdos", "tnfs://fujinet.skdev.org/msdos/fujinet/images/bluffer.img"},
}

type lobbyEntry struct {
	Game       string        `json:"game"`
	Appkey     int           `json:"appkey"`
	Server     string        `json:"server"`
	Region     string        `json:"region"`
	Serverurl  string        `json:"serverurl"`
	Status     string        `json:"status"`
	Maxplayers int           `json:"maxplayers"`
	Curplayers int           `json:"curplayers"`
	Clients    []lobbyClient `json:"clients"`
}

type lobby struct {
	endpoint string
	entry    lobbyEntry
	players  func() int
	client   http.Client

	next time.Time // when to tell the lobby even if nothing has changed
	ok   bool      // the last attempt succeeded
}

func newLobby(endpoint, public, name string, players func() int) (*lobby, error) {
	// The clients put a path behind it.
	public = strings.TrimRight(public, "/")
	u, err := url.Parse(public)
	if err != nil {
		return nil, err
	}
	if (u.Scheme != "http" && u.Scheme != "https") || u.Host == "" || u.RawQuery != "" || u.Fragment != "" {
		return nil, fmt.Errorf("%q is not a plain http:// address", public)
	}
	if len(public) > maxServerURL {
		return nil, fmt.Errorf("%q is longer than the %d characters the clients take", public, maxServerURL)
	}
	if name == "" || len(name) > maxServerName || strings.ContainsFunc(name, func(c rune) bool { return c < ' ' || c > '~' }) {
		return nil, fmt.Errorf("the name %q is not 1 to %d ASCII characters", name, maxServerName)
	}
	return &lobby{
		endpoint: endpoint,
		players:  players,
		client:   http.Client{Timeout: 5 * time.Second},
		entry: lobbyEntry{
			Game: "Bluffer Overflow", Appkey: lobbyAppkey, Server: name, Region: "us",
			Serverurl: public, Maxplayers: lobbyMax, Clients: lobbyClients,
		},
	}, nil
}

func (l *lobby) post(status string) error {
	l.entry.Status = status
	body, err := json.Marshal(l.entry)
	if err != nil {
		return err
	}
	resp, err := l.client.Post(l.endpoint, "application/json", bytes.NewReader(body))
	if err != nil {
		return err
	}
	defer resp.Body.Close()
	if resp.StatusCode != http.StatusCreated {
		why, _ := io.ReadAll(io.LimitReader(resp.Body, 500))
		return errors.New(resp.Status + ": " + string(why))
	}
	return nil
}

// update tells the lobby how many are playing, if it is time to.
func (l *lobby) update(now time.Time) {
	n := min(l.players(), lobbyMax)
	if now.Before(l.next) && (!l.ok || n == l.entry.Curplayers) {
		return
	}
	l.entry.Curplayers = n
	err := l.post("online")
	if err != nil {
		log.Printf("lobby: %v", err)
		l.ok, l.next = false, now.Add(lobbyRetry)
		return
	}
	if !l.ok {
		log.Printf("lobby: registered %s", l.entry.Serverurl)
	}
	l.ok, l.next = true, now.Add(lobbyRefresh)
}

// run keeps the lobby informed until ctx ends, and then signs off.
func (l *lobby) run(ctx context.Context) {
	t := time.NewTicker(lobbyCheck)
	defer t.Stop()
	for {
		l.update(time.Now())
		select {
		case <-ctx.Done():
			l.entry.Curplayers = 0
			if err := l.post("offline"); err != nil {
				log.Printf("lobby: %v", err)
			}
			return
		case <-t.C:
		}
	}
}
