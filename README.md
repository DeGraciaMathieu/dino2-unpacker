# dino2-unpacker

Utility for extracting data from Dino Crisis 2

## SUPPORTED FILES

| FILE | EXTRACTED |
| --- | --- |
| Any archive (372 `*.DAT`, 28 `*.TEX`) | textures and screens as PNG, music as MP3, sounds as WAV, animated models as GLB |
| ST\*.DBS | backgrounds as JPG, scenery in front of the characters and its distance as PNG |
| \*.PXL, ITEM.DAT, FILE.DAT, MAP.DAT | images as PNG |

## ARCHIVE FORMAT

Nearly every file is an archive. It starts with a 0x800-byte directory made of
0x20-byte entries, closed by the text `dummy header`:

| OFFSET | SIZE | MEANING |
| --- | --- | --- |
| 0x00 | 4 | type |
| 0x04 | 4 | stored size |
| 0x08 | 4 | load address; for a picture, x (low half) and y (high half) in video memory |
| 0x0c | 2 + 2 | width (in 16-bit units) and height, for pictures |

The payloads follow in the same order, each one aligned on 0x800 bytes.

| TYPE | CONTENT |
| --- | --- |
| 0 | raw data |
| 1 | texture, cut in tiles of 64x32 bytes |
| 2 | palette, 16-bit colours |
| 3 | sound bank, contains WAV files |
| 4 | MP3 music |
| 5 | LZSS packed data: models, stages, 320x240 screens |
| 6 | LZSS packed texture |
| 7 | letters, 28x28 pixels in 16 levels, in ASCII order (in `CORE.DAT`) |
| 8 | LZSS packed picture, row by row (in `*.DBS`) |

## MODELS

Models are found anywhere in the packed data, and saved as `.glb` files that
Blender and most 3D tools open, with their texture, skeleton and animations.

Creatures and weapons keep their textures in other files (`E00.TEX`,
`WP00A.DAT`...): leave these files next to the one you extract. Creatures with
several colours give one model for each.

| OFFSET | SIZE | MEANING |
| --- | --- | --- |
| 0x00 | 4 x 4 | addresses of the vertices, normals, triangles and quads |
| 0x10 | 2 + 2 | number of triangles and quads |
| 0x14 | 4 | number of bones |
| 0x18 | 2 + 2 | texture page and palette, in PlayStation format |
| 0x1c | 20 per bone | position from the parent (3 x 2 bytes), parent (1 byte, 0xff for none) |

A vertex has its position, relative to its bone, and the number of this bone.
The texture coordinates of triangles are shifted by one corner.

Animations can be anywhere in the packed data. Each one has a 20-byte header that starts with the number of
poses, then the poses:

| OFFSET | SIZE | MEANING |
| --- | --- | --- |
| 0x00 | 2 + 2 | date and duration |
| 0x04 | 3 x 2 | position of the root |
| 0x0a | 3 x 2 | distance covered, straight ahead for the last one |
| 0x10 | 3 x 2 per bone | rotation around x, y and z, 4096 being a full turn |

A pose takes 16 + 6 x bones bytes, aligned on 4. The game combines the axes in
the order Y, X, Z.

Creatures also have animations for skeletons of 15 or 14 bones: those of the
character they catch, on land or under water, and the `SC*.DAT` files
hold the animations of the cutscenes. They are saved on Regina's
model as `.animations.*.glb`. An attack matches the one of the same duration.

## BACKGROUNDS

A `ST*.DBS` file is a list of archives, one per camera, with:

1. the pieces of scenery to draw over the characters: a count, then for each
   one its column and row (1 byte each) and its distance (2 bytes);
2. the background, as JPEG;
3. a palette, unused by the PC version;
4. the pieces, LZSS packed: 18x18 pixels in 16-bit colours, that is 16x16 and
   a border. The highest bit of a pixel is set when it is opaque.

The last two are missing when nothing stands in front of the characters.

In 29 backgrounds, mostly those of the ship, the last file is a picture of type
8 instead: it is saved as `.sprites.png`.

The distances of the pieces are in units of about 12 game units.

## STAGES

The packed data of a `ST*.DAT` file loaded at 0x5e0000 describes the stage. It
starts with the addresses of its sections, three of which are saved as
`.stage.json`:

- 9, the cameras, in the order of the backgrounds: position, distance of the
  screen for a width of 320 pixels, and target;
- 2, the walls: closed lines seen from above, with the levels where they exist
  and the sides that are solid. They only stop who comes from the inner side:
  an area (flag 0x40) cannot be left, an obstacle cannot be entered;
- 3, the zones: which camera to show, the level of the ground, the area that
  selects it and the area that keeps it.

The section 5 holds the scripts and the texts of the stage. Every camera and
every text of the `.stage.json` tells whether something in the stage shows it,
and the doors give the stage they lead to. The last two cameras of `ST402` are
marked as never shown, but the program itself uses them for the Giganotosaurus.

The section 8 lists the objects added to the scenery: addresses of the
triangles and quads, then their numbers. They take 40 and 52 bytes, with a
position and a colour for each corner. The section 0 has 664 bytes for each
camera: the ambient light and the fog, then 32 lights of 20 bytes. The
section 1 is the graph of the places where dinosaurs can walk, the section 7
the areas where they appear.

The y axis points down, and the ground is at -1000 for each level. With the
backgrounds, their layers and the models, this is enough to draw a scene again.

## SCRIPTS

| OFFSET | SIZE | MEANING |
| --- | --- | --- |
| 0x00 | 2 | number of constants |
| 0x0c | 4 | size of the code and of the texts |
| 0x1c | | offset of each function, from here, then the code and the texts |
| 0x1c + size | 4 each | constants: addresses, offsets of the texts, large numbers |

A script runs on a stack machine. An instruction is a 16-bit word, with the
operation in its low byte and a variant in the other, followed by its operands:

| OPERATION | SIZE | MEANING |
| --- | --- | --- |
| 1, 2 | 6 | load a register, store it |
| 3 | 6 | compute; the variant is the operator |
| 4 | 2 | return |
| 5, 6 | 4 | push, pop; the variant tells where the value is: 0 for the operand itself, 1 register, 2 stack, 6 constant |
| 7 | 4 | jump, from the instruction itself; the variant is a condition, 0 for always |
| 8 | 4 | call a function of the script |
| 0x10 to 0x59 | 2 | call a function of the game, with the arguments on the stack |

Some functions of the game: 0x10 wait, 0x11 show a text, 0x12 set a flag,
0x1a add a character or a dinosaur, 0x30 door, 0x32 text shown when the player
examines an area, 0x35 object to pick up, 0x42 speak, 0x4a change the camera.

Texts use 16-bit letters: 0 is a space, 0x4000 a new line, 0x5000 a new page,
0x6000 waits for a button, 0x3000 asks yes or no, 0xf000 ends the text.

## VIEWER

Open `viewer/index.html` in a browser and choose the folder of the game: walk
in the stages with the cameras of the game, and browse its models, animations,
pictures and sounds. Nothing is sent, and no game data is included.

It also reads the first track (`.bin`) of the PlayStation disc, and shows what
the PC version does not have:

- a diary hidden in `SUBSCR6.BIN`, in 4-pixel letters, which scrolls for three
  seconds while the ship is sailing, and messages to the player in the bag;
- the movies, among which a prologue with Japanese subtitles;
- the signs of the Japanese script, still in the files of 75 stages;
- the names of 1787 working files of the developers, in `SYS_DEB.BIN`.

The disc has 2352-byte sectors (mode 2). Its archives are those of the PC
version, but types 7 and 8 are the compressed data and the compressed textures.
Backgrounds and movies are MDEC pictures (version 2), and voices are XA sounds.
The 1169 backgrounds, the 118 models and the 500 animations are the same in
both versions.

## TESTS

```
cmake -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

The Models tab has one card for each of the 135 shapes of the game, and gathers the textures
and the animations that several files give to the same creature.

The Images tab shows every picture of the game by category in one continuous
gallery, with a list to jump to a file and a full-screen view driven by the arrow keys.

The reader of the disc has its own tests: `node --test viewer/tests/*.test.js`.

The fixtures are generated by the tests, no game file is needed or included.
To also check the extraction against your own copy of the game, set
`DC2_DATA_DIR` to its `Data` directory before running `ctest`.

## AUTHOR

Krzysztof Michalski
https://github.com/krzysztof6563

## LICENSE

GPL-3.0 License
https://www.gnu.org/licenses/gpl-3.0.html

## TODO

- add global detection and extraction of WAVE and MP3 FILES:
  x - search for 0b11111111111 string? - start of mpeg frame
