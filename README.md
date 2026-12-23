# Strawberry Irrigation System

Automatic irrigation for strawberries, with a PIC16F877A microcontroller. It controls the soil moisture, the pH of the water and the level of the reservoir, and shows the current step on an LCD.

Final project at UFSC Araranguá, Computer Engineering, 2025. It includes the firmware, the Proteus simulation and the circuit board layout.

## How it works

1. The soil moisture falls below 40%.
2. The system fills the reservoir. It uses rainwater first and pumps water from the river only when needed.
3. It corrects the pH to the range of 5.5 to 6.5, adding acid or base and mixing after each dose.
4. It irrigates until the moisture reaches 60%.

A button forces the irrigation at any time, with the same safety checks. If the soil is already above 60%, it irrigates for only 10 seconds. A drain valve protects the plants in heavy rain.

## Hardware

| Part | Use |
|---|---|
| PIC16F877A | Control |
| Soil moisture and pH sensors | Analog inputs |
| 3 level sensors | Reservoir level |
| Pump, sprinkler, drain valve, mixer | Outputs |
| Character LCD | Current values and messages |

## Repository

```
MPLab/          firmware (MPLAB X project, XC8 compiler)
Simulacao/      Proteus simulation
Placa/          circuit board layout (Proteus)
TF MicMic.pdf   report, in Portuguese
TF micmic.mp4   demonstration video, in Portuguese
```

## Open the project

- **Firmware:** open `MPLab/Projeto Final.X` in MPLAB X and build with XC8.
- **Simulation:** open `Simulacao/TrabalhoFinal.pdsprj` in Proteus and load the `.hex` file created by the build into the microcontroller.

## Authors

Leticia Veran and Valentina Ragnini

The LCD library (`lcd.h`) is by [electroSome](https://electrosome.com/).
