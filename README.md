# 🏠 Smart Room — Expert Edition

An interactive 3D smart room simulation built in **C** using **OpenGL** and **FreeGLUT**. Walk around a fully furnished room and control lights, fans, TV, curtains, doors, and more — all in real time.

![OpenGL](https://img.shields.io/badge/OpenGL-1.x%2B-blue?style=flat-square)
![Language](https://img.shields.io/badge/Language-C-orange?style=flat-square)
![Platform](https://img.shields.io/badge/Platform-Windows%20(MinGW)-lightgrey?style=flat-square)

---

## ✨ Features

- 🚶 First-person camera movement with mouse look
- 🚪 Animated door (open/close)
- 🌀 Ceiling fan with smooth spin-up and spin-down
- 💡 Toggle room lights on/off
- 🪟 Sliding window with curtains
- 📺 TV with animated screen
- 🌙 Day / Night mode
- 🛋️ Fully furnished room — sofa, table, chairs, bookshelf, plants, and more
- 🖼️ All textures generated procedurally (no image files needed)
- 📍 Proximity-based interaction hints on screen

---

## 🛠️ Requirements

- Windows OS
- [MSYS2](https://www.msys2.org/) with MinGW-w64 toolchain
- FreeGLUT library
- OpenGL & GLU (usually included with MinGW)

---

## 📦 Installation

### Step 1 — Install MSYS2

Download and install MSYS2 from [https://www.msys2.org/](https://www.msys2.org/)

### Step 2 — Install dependencies

Open the **MSYS2 MinGW 64-bit** terminal and run:

```bash
pacman -Syu
pacman -S mingw-w64-x86_64-gcc mingw-w64-x86_64-freeglut
```

### Step 3 — Clone the repository

```bash
git clone https://github.com/your-username/smart-room.git
cd smart-room
```

### Step 4 — Compile

```bash
gcc main.c -o app -lfreeglut -lopengl32 -lglu32 -lm
```

### Step 5 — Run

```bash
./app
```

---

## 🎮 Controls

| Key / Input | Action |
|---|---|
| `W` `A` `S` `D` | Move forward / left / backward / right |
| `Shift` + `W/S` | Sprint |
| `Mouse` | Look around |
| `Arrow Keys` | Also look around |
| `O` | Open / Close door |
| `F` | Fan on / off |
| `L` | Toggle all lights |
| `X` | Slide window open / close |
| `C` | Open / Close curtains |
| `N` | Toggle Day / Night mode |
| `T` | Toggle TV on / off |
| `ESC` | Quit |

> 💡 **Tip:** Walk close to the door, window, or TV to see interaction hints on screen.

---

## 📁 Project Structure

```
smart-room/
└── main.c       # All source code in a single file
```

---

## 🧠 How It Works

- **Procedural Textures** — Floor (marble), wall (plaster), wood grain, brick, fabric, and TV screen are all generated in code using noise functions. No external image files are used.
- **Animation System** — Door, fan, curtains, and window all use smooth `LERP` interpolation for fluid motion.
- **Lighting** — OpenGL fixed-function lighting with support for day/night ambience changes.
- **Collision** — Basic collision detection prevents the camera from walking through walls.
- **Proximity System** — Detects when the player is near interactive objects and shows hint text.

---

## 📜 License

This project is open source and free to use for educational purposes.
