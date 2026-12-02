# Mechanizm

A game about electricity and electronics. You place real components on a board (resistors, diodes, transistors,
capacitors, relays, a transformer…), connect them with traces or wires, and turn on the power.
The outcome is determined by a physics simulation: currents, voltages, and temperatures are calculated just like in real life.
An overloaded component turns red and eventually burns out.

## What's in the game

- **Play** — 4 levels, from protecting an LED to building a 12 V → 24 V boost converter. Earn 1–3 stars upon completion.
  After a failed attempt, hints and an example solution are available.
- **Sandbox** — free building: a large board or empty space, all components with no limits.
- **Guide** — a reference card for each component: description, formula, and a small working circuit with a slider.
- **Demos** — ready-made scenes to watch and explore.

## Controls

| Action | How |
|---|---|
| select component | click in the left palette or keys 1–9 |
| place component | click on the board (preview shows placement) |
| rotate | R |
| change value of component being placed | Q / E |
| delete selected component | Delete |
| search components | Ctrl+F |
| bottom view of the board | Tab |
| run / pause | Space |
| pan and zoom | right mouse button, scroll wheel |
| fit view | Home |
| fullscreen / windowed | F11 |
| cancel, menu | Esc |

## Building

Requirements: Windows, Visual Studio 2022 (C++), CMake 3.25 or newer, and git.
Dependencies are downloaded automatically during the initial configuration.
