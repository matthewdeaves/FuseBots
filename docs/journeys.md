# FuseBots: user journeys

Each journey starts from what the player wants. **Never** is a promise the code
must keep, with a test. **Open** lists what is missing or unproved today: it is the
work list. Take a line out only when it was seen working on every kind of machine
it names, and say in the commit how. A new screen, message or rule starts here.

**Who plays:** friends and family in one house, on whatever Macs they have; some have
never seen the game, some have not used a Mac this old before.
**Why:** a quick, loud, fair laugh together. A round is two minutes; "again!" is the goal.

## J1 "Let's all play"
Wants: everyone in one match, with nothing to set up.

| Player does | Player sees and understands |
|---|---|
| Opens the game, Return on Play | The lobby; own robot marked (you) |
| Waits | Each friend's robot steps onto a podium by itself |
| Left, Right on Robot | A robot nobody else has; if it was taken, which one he got instead and why |
| Return | Ready!; who is still choosing |
| Everyone is ready | A count; a mark over his own robot, so he knows which one he is before GO |
| Plays | What is deadly, what each power-up does, time left, who is out |
| Is out | By whose bomb, or the wall, and who began the chain; his spark on the rim |
| Runs along the rim, bomb key | A mark on the tile beside it, then a crate; none where a robot stands |
| Taunt key (T or . ; two at one keyboard . and E) | His robot dances, or his spark jumps, with a sound, on every machine; at most one in two seconds; it changes nothing |
| Picks 2 v 2 in the Bots row | Who is with whom, by name; the card names both winners and both get the win |
| The walls close | From which corner; the next tile is marked at least half a second before it goes, the first for a second |
| Round ends | Who won and why in words, beside each robot its player's name, the robots knocked out and crates broken with the deciding count lit, the wins so far and needed |
| Match ends, again | The match's counts; Return plays again, Esc goes to the title; the same people stay, none left behind |

Never: a round that cannot end; two machines with different winners; a rematch without a friend who is still reading the winner's card.

## J1s "There's a server"
Wants: to play whenever somebody is there, with no one Mac in charge.

| Player does | Player sees and understands |
|---|---|
| Opens the game alone, presses ready | The lobby says the server runs the match; robots fill the seats and the match starts |
| A friend opens the game during it | He watches and is seated at the next round |
| More come than the server takes | "The server is full"; he gets the place by himself when somebody leaves |
| One of several walks away from the lobby, or never presses Return | "Starting in 20 s without Bolt", on every Mac the same number; then the match starts, and who comes back has a seat at the next round. Without a server the same, as soon as two are ready |
| The server is switched off during a round | A Mac takes over, the round goes on and everyone gets the same result |
| The server comes back | It waits for the match to end before it runs the next |

Never: the server takes a seat; a match started beside the server's; a match running with nobody there.

## J1f "My first round"
Wants: to work it out without being told. Moment by moment on a Mac with nobody else there:

| Moment | Player does | Player sees and understands |
|---|---|---|
| Title | Return | Play is chosen already; the bar says Return goes on |
| Lobby | Return | His robot, the keys, that robots fill the empty places |
| Countdown | Waits | A mark over his own robot |
| First seconds | Presses a key | His robot moves that way; crates are in the way |
| No bomb yet, 8 s | Nothing works for him | One line in the panel names the bomb key; it goes at his first bomb |
| First bomb | Stays beside it | The scorch shows where the fire ends, in time to step aside |
| Dies | Watches | By whose bomb; the rim spark and its key, named once |

Never: a page of rules before the first round; a hint over the field; a hint to somebody who has done it.

## J2 "Show me how, I'm alone"
Wants: to be playing in seconds and to learn by doing.

| Player does | Player sees and understands |
|---|---|
| Opens the game, Return, Return | A match against a bot; the keys were on the lobby screen |
| Drops a first bomb | How far it reaches (the bomb's bands: none 1-2 tiles, one 3-4, two 5 and more; arrowheads at both sides pierce), and that it can kill him: a scorch at the end of each arm in the last second, also of bombs that one will set off, which flash already |
| Sees other bombs | Whose each is: as many rivets as on that robot's face in the panel, in its colour |
| Gets away just in time | A puff, a whistle and a hop: that was close |
| Dies | What killed him; the next round comes soon |
| Wins often | Where to make the bots harder, or add more |

Never: an error or an empty wait because there is no network.
With nobody left alive but bots the walls come within 10 s; his spark pushes crates at them meanwhile. Nine waits in ten end within 51 s on each map (3000 rounds each, tests/skill.c).
Open: the goal is 45 s; one wait in eight is longer. Quicker walls would decide more rounds by themselves: they do under a third on every map.

## J3 "Two of us, one keyboard"
Wants: to share one Mac. Sets "At this computer" to 2 players; both sets of keys are shown; each robot carries its number at the start.
Never: one player's key moves the other; a held key blocks the other player's.

## J4 "Room for one more?" and "I have to go"
Wants: to join or leave without spoiling it. A late friend sees that he is watching and plays from the next round. When somebody goes, the others see that he left, which is not the same as being blown up, and play on.
Never: a freeze, a ghost robot, a kicked lobby.

## J5 "Which one do I download?"
Wants: the game on an old Mac, starting from a modern one. The README's table names his Mac, one file and the steps; the package has the game, a README and the licence.
Never: a file that arrives broken with no hint.
Open: steps not all tried on real Macs.

## J6 "Enough for today"
Esc goes back one step, always shown, also when out or watching; Quit gives back the screen, menu bar and sound as they were. In play Esc only asks, in the panel's header: a second Esc or a click there leaves, Return goes on. Where no other machine is connected the game stands still until that is answered, and it asks by itself when another program comes to the front. With others play goes on, the header says so, and the question closes by itself after 3 seconds. On the round card's question Stay is chosen. Volume, Blast crosses (where a blast will reach; on unless switched off on the title) and the lobby's choices are there again at the next start.
Never: a match lost to one stray key.

## J7 "A good game for both of us"
Wants: a beginner and a champion to have a close match. In the lobby each chooses his own head start (none, one more range, one more bomb as well); everybody sees everybody's, "+1" or "+2" behind the name. Two at one keyboard choose one each. Alone, the bots' skill is his to choose.
Never: a head start somebody does not see; a choice made for him; a rule that differs between machines.

## J8 "Well played"
Wants: to say something to the others. A few fixed words (Ready, Again, Well played, Nice one, Oops) on a key in the lobby and on the cards, shown beside the sender's robot.
Never: typed text; more than one every three seconds from one Mac; a way to be pestered: they can be switched off.
The keys are 1 to 5; 0 switches the others' words off, and that is kept.

## J9 "What a night"
Wants: to remember it. The last card of a match says who won and how (swept, or by a whisker), what told the story (first blood, most crates, the one who knocked himself out) and the evening's tally of matches won by each robot. An evening ends with eight hours without a match.
Never: an award nobody earned; a tally lost by quitting from the menu; a card that differs between machines, so no award for the closest escape: each machine knows only its own robots to the pixel.

## J10 "The same game for the old Mac"
Wants: to lose because he was beaten, not because his Mac is slow. A key pressed on an SE takes effect as soon for the others as one pressed on a fast machine, within what a player can notice.
Never: a bomb that had already burst elsewhere.
Measured on the simulated network (tests/lag.c, held by tests/budget.txt): from a key to its bomb on another machine 3 ticks from a fast Mac, 5 on average from an SE at 12 pictures a second, 6 at its busiest; at worst 3, 7 and 11. A blast is on the SE's next picture.
Open: the same with a stopwatch on two real machines.

## J11 "A Mac program like the others"
Wants: it to behave. About FuseBots in the Apple menu, its own icon, switching away and back with nothing left behind, Quit in the File menu and Command-Q, a Read Me beside it; on a Mac with less than 2 MB of memory it says so at once.
Never: a screen left black or a menu bar missing after switching; sound going on in the background.
Open: System 6, 7 and OS 9 each walked through.

## J12 "My keys"
Wants: the keys where his hands are, and to stop for the door. Each player's five keys are chosen once, on the title's page of keys (K), and kept; every hint names the keys he has. A match with one human in it can be paused; with others it cannot, and it says so. A head start, a team, a warning or whose bomb it is is never told by colour or sound alone.
Never: two actions on one key; a pause that holds other people up.
Open: a walk through every message for colour and sound.

## J13 "It never drops a frame, or a friend"
Wants: a long evening with no stall and no crash. The longest picture is within its budget, and hundreds of matches with lost and late messages and people leaving end the same on every machine.
Never: two machines with different winners.
`make -C tests soak` plays hundreds of matches; tests/budget.txt holds the slowest picture and the traffic.

## J14 "Robots with something about them"
Wants: company, not four pieces. A robot left standing fidgets, looks worried beside a lit bomb, cheers when it wins and can pull a face at the others.
Never: a habit that hides where the robot is or costs a picture in play on the SE.
The title's robots blink. Each robot has a fidget of its own, once in some five seconds of standing.
