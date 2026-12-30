# ABS Tester – CAN Page (Page 4) User Guide

Page 4 lets you:

- **Read and clear ABS fault codes** from the car's ABS module.
- **Read and clear engine fault codes**, the car's VIN and live engine data.
- **See the messages on the car's network** (the CAN bus).
- **Look back** at the codes you read and cleared before.

You can use it with the **knob on the tester** or from your **phone or laptop over Wi-Fi**.

---

## Contents

1. [What you need](#1-what-you-need)
2. [Connect the tester](#2-connect-the-tester)
3. [Connect your phone or laptop (Wi-Fi)](#3-connect-your-phone-or-laptop-wi-fi)
4. [Using the knob](#4-using-the-knob)
5. [Open page 4](#5-open-page-4)
6. [Reading the screen](#6-reading-the-screen)
7. [Read ABS fault codes](#7-read-abs-fault-codes)
8. [Clear ABS fault codes](#8-clear-abs-fault-codes)
9. [Engine codes, VIN and live data](#9-engine-codes-vin-and-live-data)
10. [See the network messages](#10-see-the-network-messages)
11. [Engine simulator (bench use only)](#11-engine-simulator-bench-use-only)
12. [History](#12-history)
13. [Problems and fixes](#13-problems-and-fixes)
14. [If the knob turns the wrong way](#14-if-the-knob-turns-the-wrong-way)
15. [Safety](#15-safety)

---

## 1. What you need

- The ABS tester.
- A USB power source for the tester: a laptop, a USB charger or a power bank.
- One of these:
  - **A car** with an OBD-II port (most cars from 2008 on). The port is usually under the dashboard, near the steering wheel.
  - **An ABS module on the bench**, with a 12 V power supply and the module's wiring diagram.
- Optional: a phone or laptop with Wi-Fi.

---

## 2. Connect the tester

### On a car

1. **Turn the ignition ON. Do not start the engine.**
2. Connect the tester's CAN wires to the car's OBD-II port:

   | Tester wire | OBD-II port pin |
   |---|---|
   | **CANH** | **Pin 6** |
   | **CANL** | **Pin 14** |
   | **GND** | **Pin 4 or 5** |

   Looking at the car's socket: pins 1–8 are on the top row (pin 1 at the left), pins 9–16 on the bottom row (pin 9 at the left). Many sockets have the numbers printed next to the pins.

3. Power the tester from USB.

> **Important for cars:** the small CAN board on the tester has a resistor
> marked **121** (or **R2**). **It must be removed before you connect to a car.**
> The car already has its own. Ask your technician if you are not sure
> whether it has been removed.

### On an ABS module (bench)

1. Using the module's wiring diagram, connect:
   - **12 V** to the module's battery pins, through a fuse. Use a supply that can give at least **3 A**.
   - **12 V** to the module's **ignition (IG)** pin. Without this the module stays off.
   - **Ground** to all of the module's ground pins.
2. Connect the tester's **CANH**, **CANL** and **GND** to the module's CAN high, CAN low and ground.
3. For bench use:
   - **keep** the resistor marked **121** on the tester's CAN board;
   - add one **120 Ω resistor** between CAN high and CAN low at the module.
4. Turn on the 12 V supply, then power the tester from USB.

---

## 3. Connect your phone or laptop (Wi-Fi)

The tester makes its own Wi-Fi network. You don't need the internet.

| | |
|---|---|
| **Wi-Fi name** | `Techroniks ABS Tester` |
| **Password** | `ABSdemo2026` |
| **Web address** | **http://192.168.4.1** |

1. Power on the tester.
2. On your phone or laptop, open **Wi-Fi settings**.
3. Choose **Techroniks ABS Tester**.
4. Enter the password **ABSdemo2026**.
5. Your phone may say *"No internet"*. **Choose "Stay connected" or "Keep".**
6. Open your web browser and go to **http://192.168.4.1**
7. Scroll down to the **CAN** card. It has the same tabs as page 4: **ABS, OBD, BUS, SIM, LOG**.

The phone and the knob work together. Whatever you start on one shows on the other.

---

## 4. Using the knob

The knob does three things:

| Action | How | What it does on page 4 |
|---|---|---|
| **Turn** | Rotate left or right | Moves between choices |
| **Press** | One short press | Selects / runs the highlighted choice |
| **Hold** | Press and hold for about 1 second | Goes back one step |

The **bottom-left corner of the screen** always tells you what the knob does at that moment.
For example, `PRESS ok  HOLD back`.

**To confirm a clear:**
- When you choose **CLEAR**, the line turns **red** and asks **SURE?**
- **Press again within 4 seconds** to confirm.
- If you do nothing, it cancels by itself.

---

## 5. Open page 4

After the logo the screen shows the **MAIN MENU**.

1. **Turn** the knob until **Diagnostic** is highlighted.
2. **Press once** to open it.

The bottom of the screen now shows **2x = MENU** and **CAN**.

**To leave page 4:**
1. **Press twice quickly.** The main menu comes back.
2. **Turn** to the one you want.
3. **Press once** to open it.

---

## 6. Reading the screen

```
+-------------------------------------------------+
|  ABS    OBD    BUS    SIM    LOG                |  <- tabs
|  o 500 kbps | message                           |  <- status light and messages
|  FIND        |                                  |
|  READ        |   results show here              |
|  CLEAR       |                                  |
|  MAKE   Any  |                                  |
|  ...         |                                  |
|  help hint   |                                  |
|  2x = MENU                                CAN   |
+-------------------------------------------------+
```

**The tabs:**

| Tab | Use it to |
|---|---|
| **ABS** | Read and clear ABS fault codes |
| **OBD** | Read and clear engine codes, read the VIN and live data |
| **BUS** | See the messages on the car's network |
| **SIM** | Pretend to be an engine (bench only) |
| **LOG** | See past reads and clears |

**The status light (left of the second line):**

| Light | Meaning |
|---|---|
| 🟢 Green | Connected and working. |
| 🟡 Yellow `SEARCH` | Searching. Please wait. |
| ⚪ Grey | Ready, waiting for you. |
| 🔴 Red | Not connected. See [Problems and fixes](#13-problems-and-fixes). |

The **message line** next to the light shows each result for a few seconds:
- **green** = done;
- **yellow** = information;
- **red** = something went wrong.

---

## 7. Read ABS fault codes

1. On page 4, **turn** to **ABS** and **press**.
2. *(Optional, but faster)* Choose the car brand:
   1. Turn to **MAKE**, press, turn to the brand, then press.
   2. The brands are: Any, Toyota (also Lexus, Subaru), Honda (Acura), Nissan (Infiniti), Hyundai (Kia), Ford (Mazda), VW (Audi, Skoda, Seat).
   3. If unsure, leave it on **Any**.
3. Turn to **FIND** and **press**.
   - The light turns yellow **SEARCH**. This can take a little while; please wait.
   - When the ABS module is found, the message line names it and the light turns **green**.
4. Turn to **READ** and **press**.
5. The fault codes appear on the right, for example `C0035`.
   - Each code shows whether the problem is **active now** or **stored from before**.
   - To see all the codes, turn to **CODES**, press, then turn to scroll. Hold to go back.
6. **Write the codes down** before you clear anything.

If **no codes** are shown after READ, the ABS module has no faults stored.

---

## 8. Clear ABS fault codes

**Repair the fault first.** Clearing does not fix anything; it only erases the codes.

1. On the **ABS** tab, run **FIND** and **READ** first (section 7).
2. Turn to **CLEAR** and **press**. The line turns red and shows **SURE?**
3. **Press again** within 4 seconds.
4. Turn to **READ** and **press** to check.

> If a code comes back right away, the fault is still there (for example,
> an unplugged wheel sensor). Check the part and its wiring.
>
> **On the bench**, some codes always come back because the rest of the car
> is missing (codes starting with **U**, and wheel sensor codes). This is normal.

---

## 9. Engine codes, VIN and live data

1. Turn to **OBD** and **press**. The tester starts talking to the engine computer by itself.
2. Use these choices:

   | Choice | What it does |
   |---|---|
   | **READ** | Reads the engine fault codes and the check-engine light status. |
   | **CLEAR** | Clears the engine codes. Press twice to confirm. |
   | **VIN** | Reads the car's VIN (chassis number). |
   | **PIDS** | A list of all live engine readings. Turn to scroll. |
   | **RATE / ID** | Leave both on **AUTO**. |

The right side shows six live boxes: **RPM, SPEED, COOLANT, BATTERY, LOAD, THROTTLE**.
RPM shows 0 while the engine is off. That's normal.

---

## 10. See the network messages

The **BUS** tab is for technicians. It shows the raw messages travelling on the car's network.

1. Turn to **BUS** and **press**. Messages start showing by themselves.
2. Open **IDS** to see the list of messages.
   - Numbers shown in **yellow** have just changed.
   - **Press** on a message to show only that one.
3. **FILTER** goes back to showing all messages.
4. **RESET** empties the list.
5. Leave **MODE** on **SNIFF**. **BRIDGE** is for bench work only.

> On many cars from 2018 and later this list stays empty: the car blocks
> it for security. Fault codes (ABS and OBD tabs) still work.

---

## 11. Engine simulator (bench use only)

> ⚠️ **Never use the simulator on a real car.** It pretends to be the
> engine computer and will interfere with the real one.

The simulator makes the tester act like an engine computer, so you can check another scan tool.

1. Turn to **SIM** and **press**.
2. Turn to **SIM** (the first line) and press. It shows **START?** Press again to start.
3. Change the values with the knob: **RPM, SPEED, TEMP, THROT** (throttle).
   - Press on a value, turn to change it, then press to set it.
   - The values change live while you turn.
4. **CODES:** choose which fault codes the simulated engine reports.
5. To stop: turn to **SIM** and press.

---

## 12. History

The **LOG** tab keeps a record of your work, even after the tester is turned off.

| Choice | What it shows |
|---|---|
| **HISTORY** | Every read and clear (ABS and engine), with the codes found. The bottom line shows when each was done. |
| **EVENTS** | Recent messages from the tester (since it was turned on). |
| **CLEAR** | Deletes the history. Press twice to confirm. |

---

## 13. Problems and fixes

| Problem | What to try |
|---|---|
| The light is **red** | Check the three CAN wires (CANH, CANL, GND). Make sure the ignition is ON. |
| **FIND** finds nothing | 1. Check the ignition is ON. 2. Set **MAKE** to **Any** and try again. 3. Try the **OBD** tab: if that works, this car's ABS module may not be supported. |
| Nothing answers at all | CANH and CANL may be swapped: swap them and try again. On the bench: check the 12 V and ignition wires to the module. |
| Message: *"find the module first"* | Run **FIND** before **READ** or **CLEAR**. |
| The knob does nothing | On page 4, hold the knob to go back a step. In the main menu, check that the bottom line says **Turn = select**; if it says **NO LINK**, check the Nano. |
| The knob turns the wrong way | See [section 14](#14-if-the-knob-turns-the-wrong-way). |
| A code comes back after clearing | The fault is still there. Repair it, then clear again. |
| The phone can't open 192.168.4.1 | Make sure the phone is still on **Techroniks ABS Tester** Wi-Fi. Turn off mobile data, then try again. |
| The phone keeps leaving the Wi-Fi | When the phone says *"No internet"*, choose **Stay connected**. |

If the problem continues, contact your technician.

---

## 14. If the knob turns the wrong way

If turning **clockwise** moves the menu **up** instead of **down**, the knob is reversed.

**The simple fix (no tools needed besides a screwdriver or pliers):**

On the Nano, **swap the knob's CLK and DT wires**:

| Wire | Now on | Move it to |
|---|---|---|
| **CLK** | A2 | **D12** |
| **DT** | D12 | **A2** |

Do not move the **SW**, **VCC** or **GND** wires.

Turn it again: clockwise should now move the menu **down**.

**For the technician (software fix instead of rewiring):**

1. In `NanoAbsTester/DeclogEncoder.h`, change `constexpr bool REVERSE = false;` to `true`.
2. Upload it to the Nano with Board: **Arduino Nano**, Processor: **ATmega328P**. If the upload fails, choose **ATmega328P (Old Bootloader)**.
3. Make the same change in `arduino-nano/NanoAbsTester/DeclogEncoder.h`.

Use **either** the wire swap **or** the software fix, not both. Doing both reverses it back.

The **speed knob** (page 1) has its own setting: swap its A0 and A1 wires, or set `REVERSE = true` in `SpeedEncoder.h`.

---

## 15. Safety

- ✅ Ignition **ON**, engine **OFF**, car **parked**.
- ✅ Write the codes down **before** clearing them.
- ❌ **Never clear codes while driving.**
- ❌ **Never use SIM or BRIDGE on a real car.**
- ❌ Don't connect to a car with the **121** resistor still on the CAN board.
- ❌ Don't leave the 12 V bench supply on with nobody watching.
