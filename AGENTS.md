# AGENTS.md — writing hxuml diagrams

This file is for AI agents. It explains the `.hxuml` text format well enough to
write correct diagrams from a description, and how to check and render them.
(A short section at the end covers working on hxuml's own source code.)

hxuml is a UML and architecture diagram editor. A diagram is a plain text file,
`*.hxuml`. The editor opens it, lays out anything that has no position, and
saves it back in the same format. **You never need to compute coordinates:
leave positions out and hxuml lays the diagram out.**

## The fast path

1. Write the file: a `diagram` line, then `node` lines, then `edge` lines.
   No `at`/`size` settings.
2. Check it: `hxuml --check file.hxuml` prints `line N: ...` for every problem
   and exits 1 if there are any. Fix them and check again.
3. Render it, if asked: `hxuml --export out.svg file.hxuml` (or `out.png`).
   `hxuml --layout file.hxuml` prints the file with the positions filled in.
4. A person can also paste your text straight into the editor with Ctrl+V. It
   is merged into the open diagram and laid out where they are looking.

`-` as the file name reads standard input: `echo "A -> B" | hxuml --export ab.svg -`.

## A complete example

```
hxuml 1
title "Online shop"
diagram class

node Customer class
| - name: String
|--
| + placeOrder(cart: Cart): Order

node Order class
| - placed: DateTime
| - status: OrderStatus

node OrderStatus enum
| PLACED
| PAID

edge Customer -> Order "places" tail "1" head "0..*"
edge Order ..> OrderStatus
```

## The format

The file is read **line by line**. Each line is one statement.

- **Words** are separated by spaces. **Text with spaces goes in double quotes:**
  `"Order service"`. Inside quotes, `\"` is a quote, `\\` a backslash and
  `\n` a line break.
- **Comments:** a line starting with `#` or `//`. After a statement, `# ` (a
  hash followed by a space) starts a comment. `#FF0000` (no space) is a colour.
- Blank lines are ignored. Indentation means nothing, except in `|` lines.
- Line endings may be LF or CRLF. The file is UTF-8 (a byte-order mark is allowed).

### Header statements (all optional)

| Statement | Meaning |
|---|---|
| `hxuml 1` | format version; write it as the first line |
| `title "Text"` | the diagram's title |
| `diagram KIND` | what kind of diagram it is (see below) |
| `layout down` / `layout right` | the direction of automatic layout (default `down`) |
| `sheet "Name"` | starts a sheet: see [Sheets](#sheets) |

`KIND` is one of `class`, `object`, `sequence`, `state`, `activity`,
`usecase`, `component`, `deployment`, `architecture`, `package`, or nothing
(freeform). The kind matters in two ways. **In `sequence` diagrams, every
top-level node except notes, frames, text and control shapes is a participant
with a lifeline.** And a node that is used in an edge but never declared gets
the kind's default shape:

| kind | default shape |
|---|---|
| `class` | class |
| `object` | object |
| `sequence` | lifeline |
| `state` | state |
| `activity` | action |
| `usecase` | usecase |
| `component`, `architecture` | component |
| `deployment` | node |
| `package` | package |
| none | rect |

### Nodes

```
node ID SHAPE ["Label"] [settings...]
| body line
| body line
|--
| body line in the next compartment
```

- **ID**: letters, digits, `_`, `.` and `-` only, no spaces. It must be unique.
  Edges refer to nodes by ID. Use readable IDs (`OrderService`, not `n7`).
- **SHAPE**: one of the shape names in the table below.
- **"Label"**: the text shown. If you leave it out, the ID is shown, so
  `node Order class` shows "Order". Use a label when the name has spaces or
  punctuation: `node OrderSvc component "Order service"`. The label must come
  right after the shape.
- **Body lines** start with `|` and belong to the node above. One space after
  the `|` is dropped. `|--` (or `| --`) separates compartments: in a class, the
  attributes go above it and the operations below.
- **Shorthand:** `SHAPE ID ...` also works, e.g. `class Order` or
  `database Db "Orders DB"`. One exception: `node X "Label"` (where a label
  rather than a shape follows the ID) is a *deployment node*.

Node settings, in any order after the label:

| Setting | Meaning |
|---|---|
| `stereo "text"` | a stereotype, shown as «text». `interface` and `enum` show «interface»/«enumeration» on their own. `stereo "abstract"` on a class shows its name in italics |
| `in ID` | this node is inside container `ID` (a package, boundary, cloud, node, component, frame, state or rect). The container grows to fit what it holds |
| `at X Y` | top-left position, in units of 1/96 inch. **Leave it out**; layout does it |
| `size W H` | a fixed size. **Leave it out**; nodes size themselves to their text |
| `fill COLOUR` | background colour |
| `line COLOUR` | outline colour |
| `text COLOUR` | text colour |
| `label "text"` | the label, as a setting (same as the quoted label after the shape) |
| `span EDGE_ID EDGE_ID` | for a `frame` in a sequence diagram: the first and last message it covers (see Sequence diagrams) |

**Colours** are `#RRGGBB`, `#RGB`, `#AARRGGBB`, or one of these names (soft
fills that suit diagrams): `red orange yellow green teal blue purple pink gray
grey white black brown`.

### Shapes

| Shape | Draws | Use it for |
|---|---|---|
| `class` | box with name, attributes, operations | classes |
| `interface` | class box with «interface» | interfaces |
| `enum` | class box with «enumeration»; body lines are the values | enumerations |
| `object` | box with the name underlined | object / instance diagrams; label like `"order1 : Order"` |
| `package` | folder with a tab | packages, modules, namespaces (container) |
| `note` | yellow note with a folded corner | comments; tie it to something with `..` |
| `actor` | stick figure, name below | people and external systems in use cases and sequences |
| `usecase` | ellipse | use cases |
| `boundary` | plain rectangle, title top left | the system boundary around use cases (container) |
| `lifeline` | box with a dashed line down | sequence diagram participants |
| `frame` | rectangle with a name tag | sequence fragments (`alt`, `loop`, `opt`, `par`), or a frame around any diagram (container) |
| `state` | rounded rectangle; body lines like `entry / ...` | states; composite states hold others with `in` |
| `start` | filled circle | initial state / activity start (no label) |
| `end` | bullseye | final state / activity end (no label) |
| `choice` | diamond | decisions and merges (no label) |
| `fork` | thick bar | fork and join (no label) |
| `action` | rounded box | activity actions |
| `component` | box with the component icon | components, services, apps (container) |
| `node` | 3D box | servers, devices, VMs, containers (container) |
| `database` | cylinder | databases and stores |
| `queue` | horizontal cylinder | queues, topics, event buses, streams |
| `cloud` | cloud; a rounded region when it holds others | the internet, a cloud provider or region (container) |
| `artifact` | box with a document icon | files, jars, images, build outputs |
| `rect` | plain box | anything else; a generic group (container) |
| `ellipse` | plain ellipse | anything else |
| `text` | just text | free text and captions |

`start`, `end`, `choice` and `fork` show no label unless you give one, and then it
appears beside the shape.

### Edges

```
edge FROM ARROW TO ["Label"] [settings...]
```

The shorthand `FROM ARROW TO ...` works too, e.g. `Customer -> Order "places"`.
If FROM or TO hasn't been declared, it is created with the diagram kind's
default shape. You can declare it later and the declaration wins.

| Arrow | Line | Ends | Meaning |
|---|---|---|---|
| `--` | solid | none | association; actor–use case link |
| `->` | solid | open arrowhead at TO | directed association; state transition; activity flow; asynchronous message; generic "calls"/"uses" in architecture |
| `=>` | solid | filled arrowhead at TO | synchronous call (sequence diagrams) |
| `<->` | solid | open arrowheads at both ends | two-way link |
| `..>` | dashed | open arrowhead at TO | dependency; return/reply message; `<<include>>` / `<<extend>>` |
| `..` | dashed | none | ties a note to something |
| `-\|>` | solid | hollow triangle at TO | generalization: FROM is the subclass, TO the superclass |
| `..\|>` | dashed | hollow triangle at TO | realization: FROM implements interface TO |
| `o--` | solid | hollow diamond at FROM | aggregation: FROM is the whole, TO the part |
| `*--` | solid | filled diamond at FROM | composition: FROM is the whole, TO the part |

(`-|>` is written with a plain `|`. The backslash above is only Markdown.)

Reversed spellings are accepted and turned around: `<-`, `<--`, `<=`, `<..`,
`<|-`, `<|--`, `<|..`, `--o`, `--*`. So are `-->` (same as `->`) and
`--|>` (same as `-|>`). The file is always saved with the forms in the table.

Edge settings, after the label:

| Setting | Meaning |
|---|---|
| `tail "text"` | text near FROM: a multiplicity (`1`, `0..*`) or a role |
| `head "text"` | text near TO |
| `route ortho` | right-angle route instead of a straight line |
| `via X Y X Y ...` | bend points the line goes through, in order from FROM to TO. **Leave it out**; a person drags bends in the editor, and a saved file keeps them. With `route ortho` the line turns corners between them |
| `id NAME` | a name for the edge. In sequence diagrams, frames refer to messages by it |
| `at Y` | sequence message: its height. **Leave it out**; messages go down in the order written |
| `else "[guard]"` | sequence message: draws a dashed divider above it in its frame, labelled with the guard (the next operand of an `alt`) |
| `line COLOUR` | line colour |
| `label "text"` | the label, as a setting |

Write `<<include>>` in a label to get «include».

### Sheets

One file can hold several diagrams, one per **sheet**: the classes of a
system, its order flow and its deployment, say. In the editor each sheet is a
tab. A `sheet "Name"` line starts a sheet, and everything after it, up to the
next `sheet` line, belongs to it: its own `title`, `diagram` kind, `layout`,
nodes and edges. **Node IDs belong to their sheet**, so two sheets can both
have an `Order`, and an edge can only join nodes on its own sheet.

```
hxuml 1

sheet "Classes"
diagram class
node Order class
node OrderLine class
edge Order *-- OrderLine tail "1" head "1..*"

sheet "Order flow"
diagram state
node Init start
node Placed state
node Paid state
edge Init -> Placed
edge Placed -> Paid "pay"
```

- A file without `sheet` lines is one sheet, as before.
- Lines before the first `sheet` line belong to the first sheet.
- Sheet names must differ. A name has any characters, in quotes.
- Use sheets when the diagrams are views of one thing. Unrelated diagrams
  are better as separate files.
- `--check` reads every sheet. `--export` writes one image per sheet, as
  `OUT-SheetName.svg`, or one sheet with `--sheet NAME` (or its number from 1).

### Layout

- Nodes without `at` are placed automatically. With `layout down`, edges point
  down: a class's parent goes above it (the arrow of `-|>` and `..|>` points up)
  and states flow downward. `layout right` turns this sideways, which suits
  architecture and use case diagrams.
- Nodes are laid out in edge order and in the order written, so put things in
  the order you want them read.
- Containers grow to hold what is inside them. Nodes inside are laid out
  inside, before the container is placed.
- If some nodes already have positions (a saved file), new nodes without
  positions are laid out below them. When you edit a saved file, **keep the
  existing `at` values** and add new nodes without positions. If the user wants
  everything rearranged, remove all `at` settings, or use Diagram > Auto Layout
  Everything (Ctrl+L) in the editor, or `hxuml --relayout`.

## Recipes

### Class diagram

```
hxuml 1
diagram class

node Shape class stereo "abstract"
| # x: int
| # y: int
|--
| + area(): double
node Circle class
| - r: double
node Rect class
| - w: double
| - h: double
node Drawable interface
|--
| + draw(g: Graphics)
node Canvas class

edge Circle -|> Shape
edge Rect -|> Shape
edge Shape ..|> Drawable
edge Canvas o-- Shape "shows" tail "1" head "*"
```

Conventions: `+` public, `-` private, `#` protected, `~` package. Attributes
are `name: Type`, operations `name(arg: Type): Result`. Use multiplicities on
associations (`tail`/`head`): `1`, `0..1`, `*`, `1..*`.

### Sequence diagram

```
hxuml 1
diagram sequence

node User actor
node App lifeline "Mobile app"
node Api lifeline "API"
node Db database "DB"

edge User -> App "tap Login" id m1
edge App => Api "POST /login" id m2
edge Api => Db "find user" id m3
edge Db ..> Api "user" id m4
edge Api -> Api "check password" id m5
edge Api ..> App "token" id m6
edge Api ..> App "401" id m7 else "[wrong password]"
edge App ..> User "home screen" id m8

node Check frame "alt [password ok]" span m5 m7
```

- Participants appear left to right **in the order their `node` lines are
  written**. Declare them all first.
- **Messages go down in the order their `edge` lines are written.** Use `=>`
  for calls, `->` for asynchronous messages and signals, and `..>` for replies.
  `A -> A` is a self-message.
- **Fragments** (`alt`, `opt`, `loop`, `par`, `break`): give the messages `id`s
  and add a `frame` with `span FIRST LAST`. The label holds the operator and
  the guard: `"loop [for each item]"`. Put the frame's `node` line **after**
  the edges. For `alt` with an else branch, put `else "[guard]"` on the first
  message of the else branch. Frames can nest.
- **Activation bars** are drawn for you from the messages; there is nothing
  to write. A `=>` call or a `->` message starts a bar on the receiver, and a
  `..>` reply from it back to the sender ends it (and any bars stacked on
  it). A self-message stacks a short bar. A bar nothing ends stops just
  after the last message its participant takes part in. In an `alt`, each
  `else` branch starts from where the previous branch started, so a reply
  in each branch ends the same bar. So: **answer every `=>` call with a
  `..>` reply** where the call returns.
- Notes go to the right; tie them to a participant with `..`.

### State machine

```
hxuml 1
diagram state

node Init start
node Idle state
node Running state
| entry / start timer
| exit / stop timer
node Paused state
node Done end

edge Init -> Idle
edge Idle -> Running "start"
edge Running -> Paused "pause"
edge Paused -> Running "resume"
edge Running -> Done "finish [all done] / save"
```

Transition labels are `event [guard] / action`. Body lines of a state hold
`entry / ...`, `do / ...` and `exit / ...`. For a composite state, put the
inner states in it with `in Outer`.

### Activity diagram

```
hxuml 1
diagram activity

node S start
node Get action "Receive order"
node Ok choice
node Reject action "Reject order"
node Split fork
node Pack action "Pack items"
node Bill action "Send invoice"
node Join fork
node Ship action "Ship"
node E end

edge S -> Get
edge Get -> Ok
edge Ok -> Reject "[out of stock]"
edge Ok -> Split "[in stock]"
edge Split -> Pack
edge Split -> Bill
edge Pack -> Join
edge Bill -> Join
edge Join -> Ship
edge Ship -> E
edge Reject -> E
```

Guards on the edges leaving a `choice` go in square brackets. Use one `fork`
to split into parallel flows and another to join them. For swimlanes, use
`frame` or `rect` containers named after the lane, with the actions placed
`in` them.

### Use case diagram

```
hxuml 1
diagram usecase
layout right

node Customer actor
node Clerk actor
node Shop boundary "Shop system"
node Browse usecase "Browse products" in Shop
node Buy usecase "Buy" in Shop
node Pay usecase "Pay" in Shop
node Refund usecase "Issue refund" in Shop

edge Customer -- Browse
edge Customer -- Buy
edge Clerk -- Refund
edge Buy ..> Pay "<<include>>"
```

Actors stay outside the `boundary`, and use cases go `in` it. `<<extend>>`
points from the extension to the base use case.

### Component and system architecture diagrams

```
hxuml 1
diagram architecture
layout right

node Users actor "Users"
node Aws cloud "AWS"
node Lb component "Load balancer" in Aws
node Svc rect "Kubernetes" in Aws
node Api component "API" in Svc
node Worker component "Worker" in Svc
node Q queue "Jobs" in Aws
node Db database "Postgres" in Aws
node Mail component "Email provider" stereo "external"

edge Users -> Lb "HTTPS"
edge Lb -> Api
edge Api -> Q "enqueue"
edge Q -> Worker
edge Api -> Db "SQL"
edge Worker -> Mail "SMTP"
```

Use containers (`cloud`, `rect`, `node`, `component`, `package`) for regions,
clusters, hosts and subsystems. Use `stereo "external"` for systems you don't
own. Put the protocol or the data on edge labels. `layout right` usually reads
best.

### Deployment diagram

```
hxuml 1
diagram deployment

node Phone node "Phone" stereo "device"
node App artifact "app.apk" in Phone
node Vm node "app-server" stereo "VM"
node Api component "api" in Vm
node DbHost node "db-server" stereo "VM"
node Db database "MySQL" in DbHost

edge App -> Api "HTTPS"
edge Api -> Db "JDBC"
```

## Writing a tutorial

hxuml can also play **tutorials**: scripts that drive the editor while a
person watches. A drawn pointer glides to the palette, drags shapes onto the
canvas, types at a readable speed and clicks, while captions explain each
step. They are in `tutorials/` beside the program, listed in
`tutorials/index.txt` (`file.rec  Title`), and appear under Help. `hxuml --play
file.rec` plays one directly. A click or key press stops a tutorial and hands
the diagram over.

```
# hxui 2
0   say "Drag a Class onto the canvas."
+20 move /side/palette#class 0.3 0.5 45
+15 dragto /view/canvas 0.3 0.35 55
+5  move /view/canvas 0.33 0.62 30
+15 type "Customer\n- name: String"
+20 press ctrl+enter
+20 move /side/palette#class 0.3 0.5 40
+10 dragto /view/canvas 0.7 0.35 50
+5  move /view/canvas 0.72 0.62 30
+10 type "Order"
+20 press ctrl+enter
+20 move /view/canvas#Customer 0.5 0.12 40
+10 click
+30 move /view/canvas#Customer.link 0.5 0.5 30
+20 dragto /view/canvas#Order 0.5 0.5 50
+300 say ""
```

- **Time:** each line starts with a frame number from the start, or `+N`: N
  frames after the step before has finished. A frame is a 60th of a second.
  Leave time to read: about 30 frames after a short caption, 90 after a long one.
- **Steps:** `say "TEXT"` shows a caption (`""` hides it).
  `move TARGET U V [FRAMES [BEND]]` glides the pointer there along a slight
  curve (BEND 0 is straight). `dragto TARGET U V [FRAMES]` drags from where
  the pointer is. `click` clicks where the pointer is, and `click 1 2`
  double-clicks. `type "TEXT" [PER_SECOND]` types it (`\n` is Enter).
  `press KEYS` presses a key, such as `ctrl+enter`, `enter`, `esc`, `ctrl+l` or `f2`.
  To hold a key through a drag (Shift locks a drag to an axis), write
  `key down 1073741834 1073741834 1 0` before it and `key up 1073741834 1073741834 0 0`
  after (1073741834 is Shift); see `tests/lock.rec`.
- **Targets** are a surface path and a point in it as fractions (0.5 0.5 is
  the middle), optionally `#SPOT` to aim at something inside it:

| Target | Is |
|---|---|
| `/view/canvas` | the canvas; U V a fraction of it |
| `/view/canvas#ID` | the node with that ID |
| `/view/canvas#ID.link` | its blue connect dot (the node must be selected: click it first) |
| `/view/canvas#FROM>TO` | the middle of the line from FROM to TO |
| `/view/canvas#FROM>TO.dot1` | on the selected line, the first dot that makes a bend (one halfway along each leg) |
| `/view/canvas#FROM>TO.bend1` | on the selected line, its first bend point |
| `/side/palette#SHAPE` | a palette row, by shape name (`class`, `state`, `start`...), scrolled into view |
| `/side/palette#ARROW` | a connector row, by arrow (`->`, `-\|>`...) |
| `/menubar#File` | a menu title |
| `/sheets#new` | the + that adds a sheet |
| `/sheets#2`, `/sheets#OrderFlow` | a sheet's tab, by number from 1 or by its name's letters and digits |
| `/sheets#close` | the close button on the tab on show |
| `/menus/menu#ExportSVG` | an item in the open menu, by its letters and digits |

- **How the editor behaves:** dropping a shape opens its text for typing.
  The first line is the name, which becomes its ID (`Customer`), and further
  lines are body lines. Ctrl+Enter finishes a node's text, and Enter finishes
  a line's label. Shapes with no name keep their made-up ID: the first
  `start` is `Start`, the first `end` is `End`. Move the pointer off a shape
  before typing so the text can be seen.
- A tutorial starts from an empty diagram. Check it with
  `HXUML_DUMP=1 hxuml --play file.rec --shot out.png`, which prints the
  diagram it leaves; `HXUML_SHOTS=5,12` adds screenshots at those seconds.

## Checklist before you answer

- Every edge's ends are IDs of nodes, spelled exactly the same (IDs are case-sensitive).
- IDs have no spaces. Labels with spaces are in quotes, right after the shape.
- Body lines start with `|`. Compartments are separated with `|--`.
- No `at`, `size` or `via` unless you are keeping them from an existing file.
- In sequence diagrams: participants are declared first, in left-to-right
  order, edges are written in time order, and frames list their messages with
  `span` (and the messages have `id`s).
- The arrow is the one the meaning calls for (generalization `-|>`, realization
  `..|>`, dependency `..>`, composition `*--`, aggregation `o--`).
- In a file of sheets, each sheet starts with `sheet "Name"` and edges only
  join nodes on their own sheet.
- Run `hxuml --check` if you can.

## The command line

```
hxuml [FILE.hxuml]                  open the editor
hxuml --check FILE                  report problems (exit 1 if any)
hxuml --export OUT FILE [--scale N] [--sheet S]
                                    write OUT as .svg or .png (N: pixels per unit, default 2);
                                    a file of sheets writes OUT-Sheet.svg for each, or sheet S as OUT
hxuml --layout FILE [OUT]           place nodes that have no position; write the result
hxuml --relayout FILE [OUT]         forget every position and lay it all out again
hxuml --play TUTORIAL.rec           open the editor and play a tutorial
```

On Windows the command line is `hxuml-cli.exe`, and `hxuml.exe` is the editor.
On macOS only the command line exists so far (`hxuml`, no editor window).

---

## Working on hxuml's source

- **Language:** C11, no dependencies beyond [hxui](../hxui) (a sibling checkout:
  surfaces, events and GPU drawing through OpenGL ES 2 / desktop GL) and the C library.
- **Build:** `make` (Linux, X11) gives `build/hxuml`. `make win` cross-compiles
  `build/hxuml.exe` and `build/hxuml-cli.exe` with MinGW-w64. `make test` runs
  the headless tests under the address and undefined-behaviour sanitizers,
  through [hxci](https://github.com/MicrogarbageLabs/hxci) (a sibling checkout
  at `../hxci`, or `HXCI=path`); `make test-alone` runs them without it.
  `make test-tutorials` plays every tutorial and checks the diagram it leaves
  (about 1.5 minutes, needs a display). `make examples` exports every example. `make dist` builds the portable
  Linux and Windows folders (program, `fonts/`, docs, examples) in `build/dist/`. Set `HXUI=path` if hxui isn't at `../hxui`.
  [hxide](https://github.com/MicrogarbageLabs/hxide) builds the same from `hxuml.hxproj` (targets `editor`, `cli`,
  `editor-win`, `cli-win`; `hxide test san` for the tests, `hxide dist` for the packages, in `dist/packages/`).
  `hxuml.hxproj` builds every `src/*.c` by itself; a new GUI-only file goes in the Makefile's `GUI` list and in the
  `exclude =` lines of the `cli` and `cli-win` targets, and a new engine file in the Makefile's `ENGINE` list.
- **Map:**
  - `src/doc.c`, `src/doc.h`: the model and the `.hxuml` reader and writer.
    **This file is the format's definition; keep this document in step with it.**
  - `src/diagram.c`: sizes, layered auto-layout, sequence layout, edge routing,
    hit testing, and all drawing through a `painter` (an interface of polygon,
    ellipse, rectangle and text).
  - `src/export.c`, `src/png.c`: SVG, and a software rasteriser plus PNG
    encoder for PNG. Both use the same painter as the screen, so exports match it.
  - `src/app.c`, `src/chrome.c`, `src/canvas.c`, `src/editor.c`,
    `src/filedlg.c`: the editor (the GPU painter, menus, palette, canvas
    interaction, text editing, file dialogs).
  - `src/sheets.c`: the sheets of the open file as tabs. The sheet on show
    lives in the app's own fields (`a->d`, undo, selection, view); the
    others are put away in `a->tabs` and swapped in when shown.
  - `src/tutorial.c`: tutorials (the Help menu list, captions, and the
    spots a script can aim at, with `chrome_spot` and `canvas_spot`).
  - `src/main.c`: the command line.
- **Unit tests** are in `tests/test.c`, written with hxci's one-header
  harness `hxtests.h`. A test is `HXTEST(name) { ... }` with `HXCHECK(expr)`,
  `HXCHECK_EQ_INT(a, b)`, `HXCHECK_EQ_STR(a, b)` (they report both values and
  carry on) or `HXREQUIRE...` (stops the test); `hxtests_note(fmt, ...)` adds
  a line to a failure's report. `.deps = { "roundtrip" }` makes a test wait
  for another (and be reported as blocked if it fails), and `.inputs = {
  "examples/x.hxuml" }` names data files it reads. hxci runs each test in its
  own process, in parallel, from the repository root, and keeps a pass until
  something it depends on changes:
  `build/hxci run` (everything), `build/hxci run hxuml/model` (one test and
  what it needs), `build/hxci run --affected` (only what your uncommitted
  changes reach), `build/hxci run --no-cache`. The binary also runs on its
  own, in one process, for a debugger: `build/tests/run_tests_hxuml [test...]`.
  CI (`.github/workflows/test.yml`) runs `make test` on every push and pull
  request, on Linux, an Apple Silicon Mac and an Intel Mac, and keeps the
  JUnit file and hxci's run directory when it fails. Keep the command-line
  sources (`doc.c`, `diagram.c`, `export.c`, `png.c`, `util.c`, `main.c`)
  portable C: they build on macOS with clang.
- **Testing the editor without hands:** `hxuml FILE --replay script.rec --shot out.png`
  replays an hxui recording (see `tests/edit.rec`), saves a screenshot, and quits.
  `HXUML_DUMP=1` also prints the resulting diagram and selection. File
  boxes and questions are drawn in the window (`src/filedlg.c`), so a script
  can drive them: `/dialog/box#Save`, `#DontSave`, `#Replace`, `#Cancel`, a place
  (`#Home`), or a file in the list by name (see `tests/files.rec`).
- **Style:** small functions, comments that say why, units are diagram units
  (1/96 inch) everywhere except hxui's fixed-point `hxu_unit`. Every format
  change needs a reader change, a writer change, a test in `tests/test.c`,
  and an update to this file.
