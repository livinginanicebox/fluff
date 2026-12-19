# Predictive Input Buffer

A Geode mod project targeting Geometry Dash 2.2091. The buffer holds a requested press while a short, conservative forward sweep indicates that the player's current hitbox would overlap a hazard. It releases the press once the projected path is clear, or after the configured horizon so it cannot hold forever. Ball mode uses the same collision guard with its own enable switch.

## Controls and configuration

On the main menu, press **F3 four times within 0.8 seconds** to open the in-game panel. It includes 16- and 64-tick presets, a draggable 1–64 tick slider, independent general/ball buffer toggles, and a close control. The same settings are also exposed in Geode's mod settings and persisted by Geode.

## Build

Build with a Geode SDK toolchain for the target platform (`geode build`). This repository contains source and metadata only; it does not include the game or SDK.

## Safety and limitations

This is a lightweight predictive guard, not a guarantee of survival. It samples a linear estimate from the current player position and velocity and tests nearby solid/hazard objects using expanded axis-aligned bounds. It does not emulate every game mode's gravity, jump buffering, moving-platform behavior, or custom level mechanics. It deliberately does not delay releases, and preserves the game's normal input when it cannot make a confident estimate.
