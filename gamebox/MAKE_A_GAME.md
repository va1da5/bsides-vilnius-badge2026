# Make your own badge game with AI

You have an idea, the AI writes the code, and the game runs on your badge. You do not need to know how to program. You need curiosity, patience, and the courage to say "no, that is not fun yet".

This guide is for all ages. Each step tells you what to do, gives you a text to copy, and says when you are done. Younger readers: do steps 1 and 2 with pen, paper and a friend, and ask a grown-up to help with the accounts and with step 4.

**The path**

| Step | You make | Tool |
| --- | --- | --- |
| [1. Define the idea](#1-define-the-idea) | `idea.md`, one page | Chat AI |
| [2. Make the visuals](#2-make-the-visuals) | `storyboard`, a few pictures | Chat AI that can make pictures or web pages |
| [3. Write the implementation prompt](#3-write-the-implementation-prompt) | `prompt.md` | Chat AI |
| [4. Start the development](#4-start-the-development) | A game you can play | Coding AI |
| [5. Test and improve](#5-test-and-improve) | A game that is fun | You, friends, coding AI |
| [6. Enjoy](#6-enjoy) | A happy player | The badge |

A **chat AI** answers in a browser or an app. A **coding AI** (also called a coding agent, for example Claude Code) works on your computer: it reads the project's files, changes them and runs the tests.

**How to use the grey boxes.** Each one is a *prompt*, a message for the AI. Copy it and replace everything in `[square brackets]`. Any language works, so write in the one you think in.

**The example.** One small invented game runs through the whole guide: **Firefly Jar**. You tilt the badge to move a jar and catch fireflies. It is not in the menu; you could be the one who makes it.

**Three rules from the start**

1. **Keep it small.** One good idea that works beats ten half-finished ones. You can always add more later.
2. **Keep private things out.** Do not give an AI your full name, address, school, passwords or photos of people. Many AI services have a minimum age, so check, or use them together with a grown-up.
3. **You decide.** An AI sounds sure even when it is wrong. Try things out instead of believing them.

## The badge card

The AI does not know your badge. Without this card it will plan a game with sound, a mouse and a big screen. You will paste the card several times, so keep it at hand.

```text
BADGE CARD: the device this game is for
- Small handheld conference badge, held in both hands, played by one person.
- Screen: 320 x 240 pixels, landscape, colour (RGB565, 65,536 colours). No touch.
- Text: 8 x 16 pixel letters, 9 pixels apart, so at most 35 characters in a line. Can be drawn larger.
- Buttons: five in ONE ROW below the screen, from left to right: MENU, UP, DOWN, LEFT, RIGHT.
  They are not arranged as a cross. MENU is for pausing and leaving.
- Tilt: a sensor measures how far the badge leans left/right and forward/back.
- Lights: 14 colour LEDs, 7 down the left side and 7 down the right side.
- NO speaker, so no sound. NO vibration. NO internet, NO second player's device.
- Speed: at most 50 pictures per second. Sending a full screen takes at least 31 ms, so a game
  where the whole picture moves runs slower (about 30 per second or less).
  Best: a mostly still background with a few moving things.
- Processor: 120 MHz, one core, no graphics chip. Simple shapes, no real 3D engine.
- Saving: a few whole numbers (best score, level) survive switching off.
```

## 1. Define the idea

**Goal:** one page that a stranger could read and then explain your game back to you.

### a. Define the core mechanic

The **core mechanic** is the thing the player does over and over: hop, aim, catch, steer. If that is fun with plain squares, the game will be fun. If it is not, no picture will save it.

1. Finish this sentence: *"You are a ... who has to ... but ..."* The "but" is the problem that makes it a game.
2. Answer five questions, one line each:

   | Question | Firefly Jar |
   | --- | --- |
   | What do I do all the time? | Tilt to move a jar, catch fireflies |
   | Which controls do I use? | Tilt to move, UP closes the lid |
   | What is difficult? | Wasps fly in too; close the lid in time |
   | How do I lose? | Three wasps in the jar |
   | Why do I play again? | To beat my best score |

3. Play it without a computer. Draw the screen on paper, use coins as the player and the enemies, and let a friend move the enemies. Five minutes show you more than an hour of thinking.
4. Count your controls. More than tilt and two buttons is hard to learn on a badge.

**Done when** you can explain the game in two sentences and a friend asks "can I try?".

### b. Brainstorm improvements

Now let the AI throw ideas at you. Most will be bad. That is normal; you need only two or three.

```text
I am designing a small game for this device:
[paste the badge card]

My idea:
[your sentence and your five answers]

Suggest 10 improvements. For each one: one sentence on what it is, one on why it makes the game
more fun, and how hard it is to build (easy, medium, hard).
Include ideas that use the tilt sensor or the LEDs. Do not write any code yet.
Finish with the three you would pick, and the one thing you would REMOVE from my idea.
```

Sort the answers into three lists:

- **Now:** the game needs it.
- **Later:** nice, but the game works without it.
- **No:** not my game.

Put at most three things in "Now". For Firefly Jar: *now*, golden fireflies worth five points. *Later*, a thunderstorm level. *No*, a shop with 20 jars.

**Done when** "Now" has at most three entries.

### c. Research similar games

Nearly every game has relatives. Looking at them is not cheating: you learn which problems others have already solved.

```text
Here is my game idea: [your idea with the "Now" list]

Name 5 existing games that are similar. For each: what the player does, what makes it fun,
what players often complain about, and one thing I could learn from it.
If you are not sure that a game exists or works as you say, tell me.
Then tell me what would be different and new in mine.
```

1. AI sometimes invents games or gets details wrong. Look up each one, for example by watching a video of it.
2. Play one or two yourself. Write down the moment you smiled and the moment you were annoyed.
3. Try the games that are already on the badge too, in the [browser version](README.md#try-it-in-the-browser) or on the badge itself. They show what the device can do.

**Done when** you have one thing to borrow, one mistake to avoid, and one thing that only your game has.

### d. If you want to make a clone

Building your own version of a game you love is a great way to learn. The trick is to have the AI describe the original very exactly first, and to build from the description. If you only say "make a game like X", it has to guess the details.

```text
Describe the game [name, and year or version] so exactly that a programmer who has never seen it could
rebuild how it plays. Cover:
1. The goal, and how you win and lose
2. Every control and what it does
3. Every object: size compared with the screen, speed, behaviour
4. All rules and scoring, with numbers
5. How it gets harder
6. The order of screens, from title to game over
7. What makes it feel good: timing, feedback, small tricks
Mark every number or rule that you are guessing with (guess).
```

Then:

1. Check the description while playing or watching the original. Correct what is wrong, and decide the "(guess)" parts yourself.
2. Adapt it to the badge:

   ```text
   Here is the description: [paste it]
   Here is the device: [paste the badge card]
   What will not work on this device? For each problem, suggest the smallest change that keeps the fun.
   ```

3. Make it yours. Change at least the name, the characters, the pictures and one rule.

**Take the idea, not the property.** Anyone may make a game about stacking falling blocks. The name, characters, pictures, music and levels of a particular game usually belong to somebody. If you want to share your game, make your own. The badge's games do this too: all have their own names and pictures.

**Done when** the description has no "(guess)" left and the game has its own name. Use it as your idea in the next step.

### e. Refine the final idea

Let the AI ask *you* questions. This is the most useful trick in the whole guide, because it finds the holes while they are still cheap to fix.

```text
Here is my game idea: [everything you have decided]
Here is the device: [paste the badge card]

Ask me questions, one at a time, about everything a programmer would need to know and that I have
not decided. Suggest an answer with each question. Stop after 10 questions at most.
Then write the final idea as one page with these headings:
Name / In one sentence / Controls / Rules / Scoring / How it gets harder / Winning and losing /
Screens / LEDs / Saved after switching off / Not in this version
```

Save the result as `idea.md`. This is a shortened one for Firefly Jar:

```text
Name: Firefly Jar
In one sentence: Catch fireflies in a jar before the night ends, but keep the wasps out.
Controls: tilt left/right moves the jar. Hold UP to close the lid. MENU pauses.
Rules: fireflies and wasps drift down. Lid open: whatever touches the jar goes in.
  Lid closed: everything bounces off. A night lasts 60 seconds.
Scoring: firefly 1, golden firefly 5.
Harder: each night has more wasps, and they fall faster.
Losing: three wasps in the jar. There is no last night.
Screens: title, playing, night done, game over.
LEDs: glow yellow with every catch, red for a wasp.
Saved: best score.
Not in this version: storms, other jars, a story.
```

**Done when** you read the page aloud and never have to say "well, it depends". The heading *Not in this version* matters most: it stops the game from growing forever.

## 2. Make the visuals

**Goal:** pictures of every important screen *before* any code exists. Changing a picture takes a minute; changing a finished game takes much longer.

Start a new chat, so that old ideas do not get mixed in.

### a. Give the screen and the controls

Paste the badge card first, then these rules for small screens:

```text
[paste the badge card]

Rules for all pictures of this game:
- Exactly 320 x 240 pixels, or larger in the same 4:3 shape.
- It must be readable on a screen that fits in a hand: big shapes, strong contrast, little text.
- Simple flat shapes that a program can draw from rectangles, circles and lines.
- At most about 12 main colours. List them as RGB values.
- Never show meaning by colour alone. Add a shape or a symbol, for people who see colours differently.
- Labels for the buttons, if needed, go along the bottom edge, in the order MENU, UP, DOWN, LEFT, RIGHT.
```

### b. Give the idea and the style

1. Paste your `idea.md`.
2. Describe the style with three words and one comparison: *"warm, dark, calm, like a paper lantern at night"*. That works better than "make it beautiful".
3. Say what you do **not** want: *"no gloomy faces, no neon"*.
4. Have your own drawing? Upload a photo of it. A wobbly pencil sketch tells the AI more than a paragraph.

### c. Ask for a storyboard

A **storyboard** is a row of pictures that shows the game like a comic. There are two ways to get one. Pick what your AI can do.

**Way 1: a web page (recommended).** The pictures have exactly the right size, and the shapes can later be drawn by the game's code.

```text
Create a storyboard for this game as one HTML page, without any external files.
Draw each screen on its own canvas of exactly 320 x 240 pixels, shown at twice that size.
Screens:
1. Title
2. The first seconds of the game
3. A normal moment
4. A dangerous moment
5. Something great happens
6. Pause
7. Game over with score and best score
Under each: what is moving, which buttons do something, what the LEDs show.
At the end: the list of colours as RGB values, and the size of every object in pixels.
```

**Way 2: generated pictures.** They are good for finding a mood, but they often contain details that the badge cannot show.

```text
Create a storyboard for this game: a sheet with 6 game screens in 4:3 shape.
Title, start, normal moment, danger, success, game over. Flat, simple pixel-art shapes, the same
characters and colours in every screen, little text.
```

### d. Review and tune

Do not say yes to the first version. Check it:

- [ ] **Arm's length:** shrink the picture to the size of the badge's screen and hold it at arm's length. Can you still tell what is what?
- [ ] **One second:** show it to someone for one second. Did they see where the player is?
- [ ] **Friend or enemy:** is it clear what is good and what is dangerous? Also in black and white?
- [ ] **Buttons:** does every screen show what you can press, where you might not know?
- [ ] **Same everywhere:** does the jar look the same in all pictures?
- [ ] **Possible:** does the background stay mostly still? If everything moves, the game gets slower.

Then ask for changes, **one or two at a time**, and say what you want instead:

| Weak | Strong |
| --- | --- |
| "It looks bad." | "The wasps look like the fireflies. Make them red with black stripes and give them a zigzag path." |
| "More exciting!" | "In screen 4, show a red edge around the picture and make the jar shake." |
| "Change everything." | "Keep screens 1 to 3. In screen 5, make the score twice as large." |

Save each version you like under a new name (`storyboard-v1`, `storyboard-v2`). Version 2 is sometimes better than version 5.

**Done when** someone who has never heard of your game looks at the storyboard and can tell you how to play it.

## 3. Write the implementation prompt

**Goal:** one document that tells the coding AI everything. A good prompt is like a good recipe: what to cook, for whom, with which kitchen, and how to tell that it is done.

### a. The hardware and the project

The chat AI has not seen the project, so give it the technical part as well. Copy this block below the badge card:

```text
PROJECT CARD: how games are built here
- Repository: bsides-vilnius-badge2026, folder gamebox/. Plain C, no operating system, no malloc.
- Read CLAUDE.md first ("Adding a game" and "Gotchas"). Then read one finished game as an example:
  bunny.c for buttons, maze.c for tilt.
- A game is one file, mygame.c, with a function mygame_run() that returns when the player leaves.
- Everything is drawn into the array fb with the functions in lcd.h, then play_frame() shows it.
  Hardware is used only through badge.h. Do not change badge.c.
- Time comes from play_ms(), which stands still during a pause. Speed must not depend on the frame rate.
- play_frame() already handles MENU: holding it pauses, then leaves the game.
- About 2 KB of memory are free. A game that needs more must use the spare picture bg (150 KB) for its
  data. Large arrays must never be local variables: the stack has 16 KB.
- Saved numbers need a new entry at the END of the list in games.h, before SAVE_COUNT.
- Tests run on the PC with "make check". It also writes screenshots to build/*.ppm.
- The browser version runs with "make web-serve".
```

The amount of free memory changes with every new game. `CLAUDE.md` has the current number.

### b. The idea and the request

Paste everything into a chat in one go and let the AI build the prompt:

```text
Write a complete implementation prompt for an AI coding agent that will build my game.
Use these documents:
[badge card]
[project card]
[idea.md]
[storyboard: the HTML, or a description of every picture, with colours and sizes]

The prompt must contain:
1. Goal: the game in three sentences
2. Hardware and project rules, unchanged from the cards
3. Controls: a table of every button and the tilt, for every screen
4. Rules: with numbers for every speed, size, time and score, all changeable in one place
5. Screens: what each one shows and how you get from one to the next
6. LEDs, and what is saved
7. Milestones: small steps, each of them playable, starting with plain shapes
8. Tests: what an automatic test can check, including that the game can be won or survived
9. Done means: a list that can be ticked off
10. Not in this version
Do not invent new features. Put everything unclear into a list of questions at the end.
```

Then check the result yourself. This takes ten minutes and saves hours:

1. Answer the questions at the end and have the answers worked into the text.
2. Compare it with `idea.md`. Was something added or forgotten?
3. Look for vague words: *fast, big, sometimes, some*. Replace them with numbers, even guessed ones. "The jar crosses the screen in 1.5 seconds" can be tested and changed; "the jar is fast" cannot.
4. Ask a fresh chat: *"Read this as the programmer. What is missing, what contradicts itself?"*

Milestones for Firefly Jar:

```text
1. A rectangle moves left and right when the badge is tilted.
2. Dots fall; touching one scores a point. The lid works.
3. Wasps, losing, nights, game over, start again.
4. The pictures from the storyboard, the LEDs.
5. Best score is saved, entry in the menu, tests, design document.
```

**Done when** the prompt answers every question you can think of. Save it as `prompt.md`.

## 4. Start the development

**Goal:** a first version that you can play.

### Get ready (once)

This part needs a computer. Ask for help if the black window with text, the *terminal*, is new to you.

1. Install Git and Podman as described in the [README](README.md#build), and get the code:

   ```bash
   git clone https://github.com/va1da5/bsides-vilnius-badge2026.git
   cd bsides-vilnius-badge2026
   ```

2. Install a coding AI and start it in this folder. Many cost money or have limits; check that first.
3. See whether everything works *before* you change anything:

   ```bash
   cd gamebox
   make web-serve
   ```

   Open http://localhost:8000. You should see the badge and its menu.
4. Make a **branch**, your own copy of the project in which you cannot break the original:

   ```bash
   git switch -c firefly-jar
   ```

### a. Give it the full prompt

Put `idea.md` and `prompt.md` into a new folder, for example `gamebox/ideas/firefly-jar/`. Files are better than pasting, because the AI can read them again later. Then write:

```text
Read CLAUDE.md, then gamebox/ideas/firefly-jar/prompt.md and idea.md in the same folder.
First make a plan, and tell me what is unclear or will not work on the badge. Do not write code yet.
```

Read the plan. It should sound like your game. Correct it now, while it is only text.

### b. Give it the storyboard

Put the storyboard into the same folder and continue:

```text
The storyboard is gamebox/ideas/firefly-jar/storyboard.html. It decides how the game looks;
prompt.md decides how it plays. If they disagree, ask me.

Build milestone 1 only. Then run "make check", and tell me what to try out in the browser.
```

Now repeat this small circle for every milestone:

1. The AI builds **one** milestone.
2. You reload the browser page and play it.
3. You say what is wrong, and the AI fixes it.
4. When you like it, save it. A saved point is called a **commit**, and you can always return to it:

   ```text
   This works. Commit it with a short message.
   ```

5. Continue: *"Build milestone 2."*

Do not skip milestone 1 because it is only a moving rectangle. If moving the rectangle already feels good, you have won half the game.

At the last milestone, ask for three things that are easily forgotten:

```text
Add the game to the menu with its own icon.
Write a design document, gamebox/FIREFLY_JAR.md: all rules, numbers and decisions, complete enough
to rebuild the game from it.
Add the game to gamebox/GALLERY.md with a short description and three screenshots (see CLAUDE.md).
```

[OWLWELL.md](OWLWELL.md), [AETHER.md](AETHER.md) and [PATCH_NIGHT.md](PATCH_NIGHT.md) show what such a document looks like.

**Done when** you can start the game from the menu, play it, lose, and start again.

## 5. Test and improve

**Goal:** turn "it works" into "one more try!". This step usually takes the longest, and that is normal.

### Test in four places

| Where | How | It shows |
| --- | --- | --- |
| Automatic tests | `make check` | Broken rules, also in the other games |
| Browser | `make web-serve` | How it looks and plays. Keys: arrows, Esc for MENU, WASD to tilt |
| Phone | `make web-phone` | How real tilting feels |
| Badge | See below | The truth: speed, buttons, screen, LEDs |

The browser is much faster than the badge, so a game can be smooth there and slow on the badge. Try the real badge early, not only at the end.

**Onto the badge:** build the file with step 4 of [Build](README.md#build), then follow [Load it onto the badge](README.md#load-it-onto-the-badge). Save a backup of your badge's firmware first, as described there. A bad version cannot break the badge for good: you can always load another one.

### Report problems so that they can be fixed

Tell the AI three things: what you **did**, what **happened**, and what you **expected**.

```text
Problem: [I closed the lid while a wasp was touching the jar]
What happened: [the wasp was counted twice and I lost at once]
What I expected: [it bounces off]
How often: [about every third time]
Where: [browser / phone / badge]

First find the cause and explain it to me in simple words. Then fix it, add a test that
would have found it, and run make check.
```

A screenshot or a short video helps when something looks wrong.

**When the AI is stuck:** if the same mistake is still there after three attempts, stop. Go back to your last commit, start a new conversation, and describe the problem again, including what has already been tried.

### Make it more fun

Let someone play who does not know the game. **Say nothing and do not help.** That is hard! Write down:

- Where did they not know what to do?
- When did they smile, and when did they sigh?
- Did they start again without being asked?

Then change **one thing at a time**, or you will not know what helped:

| You notice | Try |
| --- | --- |
| "Too hard!" in the first 30 seconds | A slower start; the first danger comes later |
| Boring after two minutes | Get harder sooner; something new every 30 seconds |
| "That was not my fault!" | A warning before every danger, for example 1 second of blinking |
| It feels slow to react | React at the press, not after the animation |
| Nobody notices a success | A flash, a jump of the score, LEDs |
| The badge must be tilted too far | More sensitivity, but a small still zone in the middle |

```text
Three people played it. [Two lost to the first wasp within 10 seconds.]
Suggest three small changes to numbers only, no new features. Explain what each will change.
```

Have all numbers kept together at the top of the file. Then you can change them yourself: open the file, change one number, reload the browser. That is your first bit of programming.

New ideas will come up now. Write them on the "Later" list. Finish this version first.

**Before you call it finished**

- [ ] `make check` passes
- [ ] Two people who do not know the game understood it without help
- [ ] Played for 10 minutes on the real badge without a freeze
- [ ] Pausing, leaving and starting again work
- [ ] The best score is still there after switching off and on
- [ ] The other games still start
- [ ] The design document matches the game
- [ ] The game is in the [gallery](GALLERY.md), with pictures of how it looks now
- [ ] Everything is committed

## 6. Enjoy

You made a game. Not "the AI made it": you had the idea, made the decisions and noticed what was not fun.

1. **Play it.** Without a notebook this time.
2. **Hand over the badge.** Watching someone fight for *your* high score is the best part.
3. **Share it.** Friends can play the browser version without a badge; [Publish it](README.md#publish-it) explains how. Say that you used AI, as this project does, and check that the names and pictures are your own. A page on the internet can be seen by everyone, so leave out your personal details; younger readers ask a grown-up first.
4. **Look back.** What would you do differently? Write down three sentences. They are worth more than any guide.
5. **Look inside.** Want to know how it works? [BUNNY.md](BUNNY.md) and [BLACKJACK.md](BLACKJACK.md) explain two of the games to people who are new to C. Or ask the AI: *"Explain my game's code to me as if I were 10 years old."*
6. **Take out the "Later" list.** There was something about a thunderstorm...
