<img src="assets/robotic-arm.svg" width="100%" alt="A black robotic arm with a red and black gripper picking up a block, beside four turning knobs">

# Robotic Arm

A 3D-printed desktop arm with four joints. You can steer it with hand signs through a webcam, or turn four knobs to move each joint yourself. Turning a knob always takes control back, even in the middle of a move.

Built as a 10-day internship project at [MindLab](https://github.com/MindLab4), winter 2026.

**Student:** Ramah Bashar Masoud<br>
**Mentor:** Hazem Abdullah

## The real arm

<table>
  <tr>
    <td width="50%" valign="top">
      <img src="media/arm.jpg" width="100%" alt="The finished arm on its white base, with the Arduino and four knobs on a breadboard behind it">
      <p>The finished arm, with its four knobs on the breadboard behind.</p>
    </td>
    <td width="50%" valign="top">
      <a href="media/gripper.mp4"><img src="media/gripper.gif" width="100%" alt="The red and black gripper opening and closing"></a>
      <p>The gripper opening and closing. <a href="media/gripper.mp4">Watch in full quality</a></p>
    </td>
  </tr>
  <tr>
    <td width="50%" valign="top">
      <img src="media/gripper.jpg" width="100%" alt="Close-up of the gripper: two 3D-printed gears, one red and one black">
      <p>One motor drives both jaws, through a pair of 3D-printed gears.</p>
    </td>
    <td width="50%" valign="top">
      <img src="media/first-motor-test.gif" width="100%" alt="A hand turning a knob while a small motor connected to an Arduino follows it">
      <p>The first test: one motor following one knob.</p>
    </td>
  </tr>
</table>

## What's in this repository

| File | What it does |
|---|---|
| [`robotic_arm/robotic_arm.ino`](robotic_arm/robotic_arm.ino) | The Arduino code: reads the knobs, listens for commands over USB, and moves the motors smoothly |

The hand signs and the material-sorting app run in Python on a laptop. Those programs are not in this repository yet. You can still drive the arm with the knobs, or by sending the command letters below.

## Parts

- Arduino Uno
- 4 × MG90S metal-gear servo motors
- 4 × 10 kΩ potentiometers (the knobs)
- A separate 5 V power supply for the motors
- 3D-printed frame

## Wiring

| Joint | Knob | Motor pin | Range | Home |
|---|---|---|---|---|
| Base, left and right | A0 | D9 | 25° to 155° | 90° |
| Shoulder, forward and back | A1 | D6 | 0° to 180° | 90° |
| Gripper, open and close | A2 | D5 | 119° to 180° | 145° |
| Shoulder, up and down | A3 | D3 | 0° to 180° | 90° |

> [!IMPORTANT]
> Power the motors from the separate 5 V supply, not from the Arduino. Connect the supply's ground to an Arduino GND pin. Four motors moving together draw more than USB can give, and the board will reset.

## Try it

1. Wire the parts as shown above.
2. Open `robotic_arm/robotic_arm.ino` in the Arduino IDE. It only needs the `Servo` library.
3. Upload it to the Arduino Uno. The arm moves to its home position, so keep the space around it clear.
4. Turn a knob to move a joint.

To test the commands without a webcam, open the Serial Monitor at 9600 baud and send a letter. Each letter moves the arm for about a quarter of a second.

| Hand sign | Letter | Movement |
|---|---|---|
| Open hand / fist | `O` / `C` | Shoulder up / down |
| One finger / two fingers | `F` / `B` | Shoulder forward / back |
| Three fingers / four fingers | `L` / `R` | Base left / right |
| Little finger / L-shape | `U` / `D` | Gripper open / close |
| Thumb only | `H` | Glide back to home |

## How it moves smoothly

- **Finer steps.** Motors are set in microseconds, which gives 1,856 steps instead of 180.
- **Easing.** Every 10 ms, each joint covers a fraction of the distance left, so it slows down as it arrives.
- **No buzzing.** Once a joint is within 1.5 microseconds of its target, it stops adjusting.
- **Steady knobs.** Each knob is read twice and the first reading is thrown away, because the previous knob can affect it.
- **Safe takeover.** While the arm is following a command, a knob has to turn by more than 60 counts out of 1,023 to take over. Electrical noise can't do it by accident.

## Sorting by texture

A separate app looks at an object through the webcam and names it as plastic, metal, paper or cardboard, or says the space is empty. It ignores colour and judges surface texture, because colourful rubbish fooled the first version. In testing it was right in 12 of 14 trials.

It runs on its own for now. Joining it to the arm, so the arm picks up and sorts what it sees, is the next step.
