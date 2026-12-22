"""
icon_art.py -- the small Finder icons, drawn pixel by pixel (resources.py).

COLOUR_32 / COLOUR_16 are in the letters of INK; MONO_32 / MONO_16 are the
black and white drawings (# black, - white). "." is outside the icon. A colour
drawing and its black and white one have the same outline, because the Finder
draws icl8 and icl4 through the mask of ICN#.
"""

# letter: (colour of the 8-bit system palette, index of the 16 colour one)
INK = {
    "#": ((0, 0, 0), 15),           # outline
    "w": ((255, 255, 255), 0),      # white shell
    "s": ((204, 204, 255), 12),     # shell in shade
    "g": ((153, 153, 204), 13),     # antenna stem and ears
    "v": ((0, 0, 51), 15),          # visor
    "c": ((102, 255, 255), 7),      # eyes
    "C": ((255, 255, 255), 0),      # glint in the eye
    "o": ((255, 102, 0), 2),        # antenna ball, chest lamp
    "r": ((204, 51, 0), 3),
    "y": ((255, 255, 0), 1),        # spark
    "Y": ((255, 153, 0), 2),
    "b": ((51, 51, 102), 14),       # bomb
    "B": ((153, 153, 204), 13),
    "d": ((0, 0, 51), 15),
    "k": ((153, 102, 51), 11),      # fuse
    "j": ((255, 204, 51), 1),       # brass cap
}

COLOUR_32 = """
.........#oooo#.................
........#ooyooo#................
........#oywooo#................
........#oyooro#................
........#ooooro#................
.........#ooro#........Y...Y...Y
.......##########.......Y..Y..Y.
.....##wwwwwwwwww##......YYyYY..
....#wwwwwwwwwwwwww#....YYywyYYY
...#wwwwwwwwwwwwwwww#....YYyYY..
..#wwwwwwwwwwwwwwwwws#.....Y..Y.
.#wwww############wwws#....Y...Y
.#ww##vvvvvvvvvvvv##ws#...#k##..
.#w#vvvvvvvvvvvvvvvv#s#...#k##..
#ww#vvvvvvvvvvvvvvvv#ss####k#...
#w#vvvvvcvvvvvvcvvvvv#s#yjj#j#..
#w#vvvvCCcvvvvCCcvvvv###yjjjj#..
#w#vvvvcccvvvvcccvvv##b#jjjjj#..
#w#vvvvcccvvvvcccvv#bbbb#####...
##w#vvvvcvvvvvvcvv#bbbbbbbbbb#..
.#w#vvvvvvvvvvvvv#bbbbBBbbbbbd#.
.#sw##vvvvvvvvvv#bbbbBBbbbbbbbd#
..#sww###########bbbBBbbbbbbbbd#
...#sswwwwwwwwws#bbbBbbbbbbbbbd#
....#sssssssssss#bbbbbbbbbbbbbd#
.....##sssssssss#bbbbbbbbbbbbdd#
.....#w##########bbbbbbbbbbbbdd#
.....#wwwwwoooww#bbbbbbbbbbbddd#
....#wwwwwwooowww#bbbbbbbbbddd#.
....#wwwwwwooowwww#bbbbbbbddd#..
.....#wwwwwwwwwwww##dddddddd#...
.....#wwwwwwwwwwww#.##dddd##....
""".split()

MONO_32 = """
.........######.................
........###-####................
........##--####................
........##-#####................
........########................
.........######........#...#...#
.......##########.......#..#..#.
.....##----------##......#####..
....#--------------#....###-####
...#----------------#....#####..
..#------------------#.....#..#.
.#----############----#....#...#
.#--################--#...####..
.#-##################-#...####..
#--##################--######...
#-######-######-######-#---#-#..
#-#####---####---###--##-----#..
#-#####---####---##-####-----#..
#-#####---####---#-##########...
##-#####-######-#-############..
.#-#############-#####--#######.
.#--###########-#####--#########
..#---#########-####--##########
...#------------####-###########
....#-----------################
.....##---------################
.....#-########-################
.....#-----###--################
....#------###---##############.
....#------###----############..
.....#-------------##########...
.....#------------#.########....
""".split()

COLOUR_16 = """
....###.....#Y#.
...#yoo#...#YwY#
...#ooo#...##Y#.
....#####.#k##..
..###wwww#k#....
.#wwwwwwww#w#...
#wwwwwwwwwwws#..
#wwwwwwwwwwws#..
#wwwvvvvvvwws#..
#wwvccvvccvws##.
#wwvccvvccvws##.
#wwvccvvccvws##.
#wwwvvvvvvwws#..
#ssssssssssss#..
.#ssssssssss#...
..###ssss###....
""".split()

MONO_16 = """
....###.....#-#.
...#-###...#---#
...#####...##-#.
....#####.####..
..###----###....
.#--------#-#...
#------------#..
#------------#..
#---######---#..
#--#--##--#--##.
#--#--##--#--##.
#--#--##--#--##.
#---######---#..
#------------#..
.#----------#...
..###----###....
""".split()
