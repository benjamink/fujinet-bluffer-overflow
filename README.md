# Bluffer Overflow

A party game of lies for the FujiNet, after the model of Fibbage: everybody
gets the same obscure fact with a word missing and makes up an answer, then
tries to find the truth among the lies. Fooling others scores, and so does
not being fooled. Two to eight players, each on a computer of their own, of
any supported kind; bots fill the empty chairs. Others can watch.

| Client | Runs on | fujinet-nio | Original firmware |
|---|---|---|---|
| `msdos` | 8088, 256K, DOS 3.3; VGA, EGA, CGA or MDA/Hercules | yes | yes |
| `amiga` | 68000, 512K, Kickstart 1.2 | yes | no: fujinet-lib has no Amiga version |
| `atari` | 8-bit with 48K; switches the built-in BASIC off by itself, but no cartridge | yes | yes |
| `c64` | Commodore 64, PAL or NTSC | yes | yes |
| `coco` | Color Computer 1 or 2 with 32K and Extended BASIC | no: fujinet-nio has no CoCo support | yes |
| `apple2` | II+ with 64K, IIe, IIc, IIgs; 5.25" ProDOS disk | no: fujinet-nio has no Apple II support | yes |

## Playing

Enter a name, then start a game or join one from the list or with its
four-letter code. The host presses `S` to start; `B` adds a bot.

- Seven questions: three at single points, three at double, one at triple.
- The truth is worth 1000 points, each player who falls for your lie 500.
- `Tab` (C64: `F1`, CoCo: `Clear`) offers a stock lie. Used as it is, it earns half.
- `Esc` (C64: `Run/Stop`, CoCo: `Break`) leaves. If a machine was reset, join the same game under the same
  name to get the seat back.

`WATCH A GAME`, below `JOIN WITH A CODE`, lists all games, running ones, too.
Watchers see what the players see, and nobody waits for them. `H` on the title
screen shows the high scores: the best game of each player who stayed to the
end. The server's web page has more of them, with wins and games played.

Cursor keys or digits choose, `Return` confirms. On the Atari and the C64
(port 2) a joystick chooses, too; on the Atari `-` and `=` work without Control.

The name and the server are kept in `bluffer.cfg` (Amiga, and MS-DOS with
fujinet-nio) or in the FujiNet's app keys (all others). The clients for the
original firmware can also be started from the FujiNet game lobby: they take the
server chosen there, and the lobby's player name if they have none yet.

The Apple II's disk starts the game by itself. A II+ does not look for a FujiNet
when it is switched on: press Reset and type `PR#7`, or the number of the
FujiNet's slot. It has no `Tab` and no up and down keys either: `Control-I` offers
the lie, left and right choose.

The CoCo's blue and orange come from the television, and can be the wrong way
round after switching on: press Reset until they please. RGB and black and
white screens show stripes instead.

## Server

One Go program without dependencies; games are in memory, and the high scores in
a file if `-scores` names one.

    make test                      # needs Go 1.24
    make server                    # build/bluffer-server
    build/bluffer-server -addr :8080 -scores scores.json

or

    docker build -t bluffer server
    docker run -d --restart=always -p 8080:8080 -v bluffer:/data bluffer

`server/bluffer.service` is a systemd unit. Both keep the high scores. To remove
a name, stop the server and edit the file.

The server's address, opened in a browser, shows the high scores.

The clients' default is `http://bluffer-overflow.skdev.org` (`DEFAULT_SERVER` in
`src/bluffer.h`). On a public host, put a web server in front of it:

    server {
        listen 80;
        server_name bluffer-overflow.skdev.org;
        location / { proxy_pass http://127.0.0.1:8080; }
    }

Answer on port 80 directly instead of redirecting to HTTPS; a redirect costs
every poll a TLS handshake on the FujiNet.

To try it from a computer on the local network:

    build/bluffer-server
    sudo ufw allow from 192.168.0.0/16 to any port 8080 proto tcp
    # and afterwards
    sudo ufw delete allow from 192.168.0.0/16 to any port 8080 proto tcp

then give the client that address, `BLUFFER 192.168.1.5:8080`, or enter it
under SERVER.

`-lobby` lists the server in the [FujiNet game lobby](http://fujinet.online:8080/docs),
under the address players reach it at, and keeps the number of players there up
to date:

    build/bluffer-server -addr 127.0.0.1:8080 -lobby http://bluffer-overflow.skdev.org

`-lobby-name` is the name it has there, `Main Server` if not given. The address can
have 40 characters. The lobby starts the disk images listed in `server/lobby.go`.

`-questions file.json` replaces the 500 built-in questions; `server/questions.json`
shows the format, and the server checks the file when it starts. `src`, which the
server ignores, is the page that backs up a question.
[PROTOCOL.md](PROTOCOL.md) has all a new client needs to know.

## Building the clients

The layout is [MekkoGX](https://github.com/FozzTexx/MekkoGX)'s.
`FUJINET` chooses the firmware, `nio` (the default) or `fujinet`:

    make nio-lib FUJINET_NIO_LIB=~/src/fujinet-nio-lib    # once
    make msdos amiga atari c64
    make msdos atari c64 coco apple2 FUJINET=fujinet

The results are in `r2r/nio/<platform>` and `r2r/fujinet/<platform>`, each
with a disk image.

- `make nio-lib` builds fujinet-nio-lib and copies it to `lib/`. It needs the
  toolchains of the targets in `NIO_TARGETS` (by default all that fujinet-nio-lib has).
- MS-DOS needs Open Watcom, the Atari cc65 and dir2atr, the C64 cc65 and
  cc1541, the CoCo cmoc, lwtools and decb, the Apple II cc65 and
  AppleCommander. The [defoogi](https://github.com/FozzTexx/defoogi) container has them
  all: `defoogi make c64`.
- The Amiga needs amiga-gcc and amitools (`xdftool`), which defoogi lacks.
- `NIO_MSDOS=serial` makes an MS-DOS program that drives COM1 itself instead
  of going through `FUJINET.SYS` (run `make nio-lib` with it, too).

### Source

- `src/`: the game (`main.c`), the protocol (`proto.c`), and what a platform
  has to provide (`bluffer.h`)
- `src/nio`, `src/fujinet`: the network, one for each firmware
- `src/msdos`, `src/amiga`, `src/atari`, `src/c64`,
  `src/coco`, `src/apple2`: screen, keys and sound
- `src/planar`: art and proportional text for 320 x 200 in 16 colors;
  `src/cells`: text on character screens; `src/filecfg`: settings in a file;
  `src/appkey`: settings in the FujiNet; `src/fonts`: the fonts.
  Platforms take these in with `PLATFORM_COMBOS`.
- `tools/mkart.py`: draws the logo and the faces for every platform
- `tools/mkfonts.py`: puts the fonts into `src/fonts/fonts.c`,
  and with fewer characters into `src/coco/fonts.c`, in the Apple II's format into
  `src/apple2/fonts.c`
- `tools/mkreadme.py`: makes the `README` programs of the C64's, the CoCo's
  and the Apple II's disk
- `third_party/propfont`: the C64's and the Apple II's text renderer

For another platform, write the `ui_*` functions of `bluffer.h` in
`src/<platform>`, and add it to `PLATFORMS`.

## Fonts

The Amiga, VGA, EGA, C64, CoCo and Apple II text is Helvetica Bold from the X Window System, in the
`.pf` format of Noah Burney's [propfont](https://github.com/nwah/propfont), which also draws it on the C64 and the Apple II
(MIT license, `third_party/propfont/LICENSE`).
Copies of the programs have to come with the notice in
`src/fonts/COPYING.adobe`; the disk images have both in their read-me files.

## License

Copyright (C) 2026 Benjamin Krein. GNU General Public License, version 3: see
[LICENSE](LICENSE). It comes without any warranty.

Not covered by it, as they are other people's work:

- `third_party/propfont`: Noah Burney, MIT license
- the fonts in `src/fonts/fonts.c`, `src/coco/fonts.c` and `src/apple2/fonts.c`: Adobe Systems and
  Digital Equipment Corporation, `src/fonts/COPYING.adobe`
- `mekkogx`: [MekkoGX](https://github.com/FozzTexx/MekkoGX), by its authors
