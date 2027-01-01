# Bluffer Overflow protocol

Plain HTTP GET, plain ASCII, one line per record. A client needs nothing but a
way to fetch a URL and split lines at `|`. Nothing in it depends on the
client's platform.

- Every reply has status 200 and ends with a line holding a single dot. A
  reply without it was cut short: ask again.
- Lines end in LF. The first character says what the line is; the fields after
  it are separated by `|`, which never appears in a text.
- All texts are printable ASCII. Names, topics and answers are in capitals.
- A reply is never longer than 903 bytes.
- `E<message>` instead of the expected line means the request was refused. The
  message, 38 characters at most, is meant for the player.
- Clients ignore lines they do not know.

## Requests

| Request | Reply |
|---|---|
| `/l` | `L<code>\|<players>\|<max>\|<host's name>` for up to 8 games that can be joined |
| `/l?w=1` | the same for games that can be watched: running ones, too |
| `/t?n=<name>` | the high scores, see below |
| `/n?n=<name>` | new game: `J<code>\|<token>\|<slot>` |
| `/j?r=<code>&n=<name>` | join a game: `J...` as above |
| `/s?r=<code>&t=<token>&v=<version>` | the state, or `=<seconds left>` if it still is that version |
| `/a?r=<code>&t=<token>&k=<kind>&q=<question>&x=<value>` | `K`, or `H<text>` for a suggestion |

Joining under the name of a player who has not polled for 8 seconds takes
that seat over, so a machine that was reset can come back, even mid-game.

With `t=W` instead of a token, `/s` shows the game to somebody who only watches.
It needs no seat and works in every phase; `M` is 8, which no player has. There
is nothing a watcher can send, and nothing to leave: just stop asking.

Actions (`k`):

| Kind | Phase | Meaning |
|---|---|---|
| `S` | L | start (host only) |
| `B`, `K` | L | add a bot, remove a bot |
| `C` | C | choose topic `x` (from 0; picker only) |
| `L` | W | my lie is `x`, up to 28 characters |
| `H` | W | suggest a lie; using it as it is earns half |
| `V` | V | I believe option `x` (from 0) |
| `P` | F | back to the lobby for another game |
| `Q` | any | leave |

`q` is the question's number from the state, so that a late action cannot
hit the next question. Repeating an action whose reply was lost does no harm.

## State

    V17                          version
    PW                           phase
    T84                          seconds left, 0 for no limit
    GWDQP                        code of the game
    M0                           my slot; 8 when only watching
    Q1|7|1000|500                question 1 of 7; points for the truth, for each fool
    U0|AMY|1500|0|HD             slot, name, score, points just won, flags
    XSir Nils Olav is a ____.    the question
    CNORWAY                      its topic
    AMY LIE                      what I sent: my lie (W) or my choice (V)
    OY|MY LIE                    an option (V) or topic (C); Y = my own lie
    RL|500|POLAR BEAR|2|13       reveal: kind, points, text, authors, fooled
    .

Phases: `L` lobby, `C` choosing a topic, `W` writing lies, `V` voting, `R`
reveal, `S` scores, `F` final scores. The server moves the game on by itself.

Player flags: `H` host, `B` bot, `D` done with this phase, `X` away, `K`
picks the topic. In `S` and `F` the players are sorted by score.

Reveal kinds: `L` a player's lie, `D` one of the house's, `T` the truth. The
last two fields are slot digits: `13` is slots 1 and 3. For `L` the points are
the total for the lie, for `T` what each of those who chose it gets.

Clients poll `/s` every two seconds, less often while the player is typing.

## High scores

`/t` answers with a state of phase `H`, so that the code for scores can show it:
up to eight `U` lines with the best game of each player, the best first. Slot is
the place from 0, and `M` the place of `<name>`, or 8.

    V0
    PH
    T0
    M1
    U0|AMY|15000|0|
    U1|BEN|10500|0|
    .

`/` is a web page with the first 50, their wins and the games they have played.
