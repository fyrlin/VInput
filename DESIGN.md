---
version: alpha
name: VInput
description: The web pages of the mod
colors:
  primary: "#1B2A41"
  soft: "#3A475C"
  rule: "#D0ACA3"
  wall: "#F5E1D8"
  cap: "#FFFAF3"
  press: "#FBEEE6"
  yours: "#9FD8CC"
  alarm: "#9C1C2E"
  now: "#EE93A6"
  lamp: "#F8E3BF"
  on-dark: "#FFFAF3"
typography:
  mode:
    fontFamily: ITC Avant Garde Gothic, URW Gothic, Century Gothic, Futura, sans-serif
    fontSize: 46px
    fontWeight: 700
    lineHeight: 1
  body:
    fontFamily: Helvetica Neue, Arial, Liberation Sans, sans-serif
    fontSize: 15px
    fontWeight: 400
    lineHeight: 1.45
  key-action:
    fontFamily: Helvetica Neue, Arial, Liberation Sans, sans-serif
    fontSize: 12px
    fontWeight: 400
    lineHeight: 1.2
rounded:
  key: 4px
  small: 3px
spacing:
  key-gap: 4px
  column: 14px
  row: 20px
components:
  key:
    backgroundColor: "{colors.cap}"
    textColor: "{colors.primary}"
    typography: "{typography.key-action}"
    rounded: "{rounded.key}"
    height: 68px
  key-unused:
    backgroundColor: "{colors.wall}"
    textColor: "{colors.soft}"
  key-yours:
    backgroundColor: "{colors.yours}"
    textColor: "{colors.primary}"
  key-pressed:
    backgroundColor: "{colors.now}"
    textColor: "{colors.primary}"
  bar:
    backgroundColor: "{colors.primary}"
    textColor: "{colors.lamp}"
  button:
    backgroundColor: "{colors.cap}"
    textColor: "{colors.primary}"
    rounded: "{rounded.key}"
  button-hover:
    backgroundColor: "{colors.press}"
    textColor: "{colors.primary}"
  chip-measurement:
    backgroundColor: "{colors.rule}"
    textColor: "{colors.primary}"
  warning:
    backgroundColor: "{colors.alarm}"
    textColor: "{colors.on-dark}"
---

## Overview

Ocean Drive at dusk in 1986, as on a sun-bleached postcard: pastel art deco hotels, palms, a white coupe on its way home. Under the picture lies the keyboard card that came in the box with a PC game, with the action written on every key.

One person reads it at arm's length, in the middle of a game, to answer one question: what does this key do? The street sets the mood once, at the top. The keyboard is the page.

## Colors

The paint of the hotels, not the neon. Every colour has one job.

- **Navy** (primary) is the night, the road and the ink: the bar, all text, all outlines, the chosen mode.
- **Wall** is shell pink plaster, the ground of every page.
- **Cap** is a key that does something, and every other thing that can be pressed. A key without a use stays the colour of the wall.
- **Now** is flamingo: a key held down at this moment, the switch that is on, the handle of a slider, the name of the program.
- **Yours** is seafoam: only what the player changed.
- **Lamp** is the light in the windows and the text on navy.
- **Alarm** is only for something the player has to do now, or that was not saved.

## Typography

The name of the mode is a title in the sky, slanted, with a hard navy edge. Headings use the same geometric letters, everything that is read uses a plain sans-serif. Both come from the computer, nothing is downloaded.

## Layout

From top to bottom: the street with what is on, the mouse, the keys, and a closed part with the measurements. Double lines, like the ledges of the hotels, separate them. Nothing sits in a box unless it can be pressed or needs an answer.

The keys lie where they lie on a real keyboard, and the mouse buttons lie beside the list. The number pad appears when it is of use.

On a narrow screen the list comes first and the keyboard is one press away. In a low window the street shrinks, so that warnings and keys have the room.

## Elevation & Depth

Flat colour throughout. A key that does something has a thicker lower edge.

## Shapes

Keys and buttons have the small round corner of a key cap.

## Voice & Content Strategy

Say it once, in the words of the player. A control that explains itself gets no label. A state is only named when it is not the usual one: nothing says "in use" before something was changed, and "Saved" replaces it. Warnings say what to do.

## Do's and Don'ts

- **Don't** use neon purple, gradients, glows, blur or a grid running to the horizon. That is the copy of a copy.
- **Don't** use names, logos or pictures from the games. The street is drawn for this project.
- **Don't** write a line under a heading that repeats it, or add a legend. If a sign needs one, change the sign.
- **Don't** use flamingo, seafoam or the red as decoration outside the picture.
- **Don't** invent numbers, quotes, logos or users.
- **Do** keep every warning in view, wherever the page is scrolled to.
- **Do** keep text on the wall and on navy at 7:1 or better.
