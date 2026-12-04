# Monitor de proximitate cu STM32 și CAN

Două plăci Blue Pill cu **STM32F103C8T6** măsoară și afișează distanța până la un obstacol. Prima citește senzorul ultrasonic HC-SR04; a doua afișează datele pe un OLED SSD1306 și comandă avertizorul sonor. Plăcile comunică prin CAN la 500 kbit/s.

![Randare a carcasei monitorului de proximitate](04_Randari/01_Perspectiva.png)

## Fișiere

- [Imprimare 3D](01_Imprimare) și [probe de montaj](02_Probe_montaj)
- [Ansamblu](03_Ansamblu) și [randări](04_Randari)
- [Firmware și fișiere pentru programare](05_Firmware)
- [Fotografii](06_Fotografii/Galerie.md), [simulări OLED](07_Simulari_OLED) și [conexiuni](08_Conexiuni/Conexiuni.md)

## Programare

Fișierele [HEX](05_Firmware/binare) se încarcă prin SWD cu ST-Link la adresa `0x08000000`, cu placa alimentată și BOOT0 pe 0. Pentru compilare cu PlatformIO, din folderul `05_Firmware`:

```sh
pio run -e achizitie -e monitor
```
