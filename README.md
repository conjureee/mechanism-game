# Mechanizm

**English** | [Polski](README.pl.md)

A game about electricity and electronics. You place real components on a board (resistors, diodes, transistors,
capacitors, relays, a transformer…), connect them with traces or wires, and turn on the power.
The outcome is determined by a physics simulation: currents, voltages, and temperatures are calculated just like in real life.
An overloaded component turns red and eventually burns out.

> The in-game text is currently in Polish. Menu names below are given in English with the Polish label in brackets.

## What's in the game

- **Play** (*Graj*): 4 levels, from protecting an LED to building a 12 V → 24 V boost converter. Earn 1–3 stars upon completion.
  After a failed attempt, hints and an example solution are available.
- **Sandbox**: free building on a large board or in empty space, with all components and no limits.
- **Guide** (*Poradnik*): a reference card for each component with a description, a formula, and a small working circuit with a slider.
- **Demos** (*Pokazy*): ready-made scenes to watch and explore.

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

```
cmake --preset vs
cmake --build build/vs --config Release
build/vs/Release/mechanizm.exe
```

To jump straight into a chosen level:

```
build/vs/Release/mechanizm.exe --level assets/levels/02_diode.json
```

The project can also be opened and built in CLion with its bundled MinGW toolchain.

## How it works

1. **Board → nodes.** Connected pieces of copper form a single node with one voltage.
2. **Components → equations.** Each component is a rule between nodes (for example Ohm's law). Kirchhoff's laws
   give a system of equations `G · V = I`, solved with Gaussian elimination (nodal analysis, as in SPICE).
3. **Diodes and transistors** are nonlinear, so they use Newton's method: guess the voltages, linearize, correct.
4. **Time** advances in steps of 1/240 s, and the circuit is solved in 1/960 s substeps. Capacitors and coils use the implicit Euler method.
5. **Heat.** Each component has a heat capacity and cools down to the ambient temperature. If it gets too hot, it breaks.
6. **Scoring.** The level goal (for example "the bulb stays lit for 3 s") is checked during the run. Some levels then
   repeat the circuit under different conditions, so you can't win by accident.

## Code

C++20 and CMake. Libraries: SDL3 (window and input), OpenGL 3.3 (graphics with custom shaders), Dear ImGui (interface),
Jolt Physics (mechanics), nlohmann/json (level files).

```
src/core    vectors, units
src/sim     physics: circuits, heat, magnetism, mechanics
src/game    levels, components, goals, stars, saved progress
src/render  scene drawing
src/ui      panels and screens
src/app     window, game loop, editor
assets      levels, solutions and demos (JSON)
```

Each layer only uses the layers below it. Code style rules (in Polish): [`docs/STYL-KODU.md`](docs/STYL-KODU.md).
Code comments are in Polish; physics formulas are marked with `WZÓR:`.
Player progress is saved in `%APPDATA%\Mechanizm`.

## Authors

Maksym Demchenko, Eryk Gomółka, Michał Wietrzyński
