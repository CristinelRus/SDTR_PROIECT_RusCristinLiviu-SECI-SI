# Monitor de proximitate cu două STM32

Montaj de banc pentru măsurarea distanței și avertizarea de proximitate. O placă Blue Pill citește senzorul HC-SR04, iar a doua afișează distanța pe un OLED SSD1306 și comandă avertizorul sonor. Carcasa este imprimată 3D și lasă acces la ambele plăci prin fereastra de acces.

<p align="center">
  <img src="06_Fotografii/01_Fata.jpg" alt="Prototipul văzut dinspre senzorul ultrasonic" width="46%">
  <img src="06_Fotografii/02_Spate.jpg" alt="Panoul OLED, butonul portocaliu și portul USB-C" width="46%">
</p>

[Galeria montajului](06_Fotografii/Galerie.md) · [Conexiuni](08_Conexiuni/Conexiuni.md) · [Fișiere de printare](01_Imprimare) · [Program pentru plăci](05_Firmware/binare)

## Cum funcționează

- **STM1 — achiziție.** Declanșează o măsurătoare la 100 ms și transmite distanța sau starea de ecou absent.
- **STM2 — afișare și avertizare.** Filtrează măsurătorile și afișează distanța, starea legăturii și datele de diagnostic. O apăsare scurtă schimbă pagina. O apăsare lungă comută sunetul.
- **Comunicație.** Ediția CAN folosește exclusiv magistrala CAN la 500 kbit/s între cele două plăci. ## OLED și avertizare

<p align="center">
  <img src="07_Simulari_OLED/distanta.png" alt="Distanță 28,4 cm și stare ATENTIE" width="32%">
  <img src="07_Simulari_OLED/Ecou_pierdut.png" alt="Distanță indisponibilă și ecou pierdut" width="32%">
  <img src="07_Simulari_OLED/sunet.png" alt="Meniul SUNET cu avertizorul oprit" width="32%">
</p>

Capturile sunt previzualizări desenate de funcția de afișare din firmware, cu valori demonstrative. Avertizorul emite impulsuri de 70 ms din ce în ce mai dese sub 45 cm, apoi sună continuu după confirmarea distanței de maximum 5 cm. La pierderea ecoului, ecranul indică lipsa măsurătorii.

### Simulările din etapa de proiectare

![Cele șase ecrane simulate în etapa de proiectare](07_Simulari_OLED/Simulari_proiectare.png)

Planșa din etapa de proiectare, cu etichetele traduse, ilustrează interfața din versiunea 2.1. Distanța, contoarele CAN și timpii din imagini sunt valori de exemplu folosite pentru verificarea afișajului.

## Compilare și programare

Imaginile HEX din [binare](05_Firmware/binare) sunt pentru programare prin SWD cu ST-Link, începând de la adresa `0x08000000`. Leagă SWDIO, SWCLK și GND, cu placa alimentată și BOOT0 pe 0.

Cu PlatformIO Core instalat, compilează din folderul `05_Firmware`:

```sh
pio run -e achizitie -e monitor
```

Poți programa placa conectată cu `pio run -e achizitie -t upload` pentru STM1 sau `pio run -e monitor -t upload` pentru STM2. După pornire, pagina Legătură de pe OLED arată cadrele CAN recepționate și erorile magistralei.

## Carcasa

Folderul [03_Ansamblu](03_Ansamblu) conține fișierele Blender, STEP și 3MF. STL-urile sunt grupate pe culori în [01_Imprimare](01_Imprimare), iar piesele de verificare sunt în [02_Probe_montaj](02_Probe_montaj). Variantele pentru pieptenii Dupont folosesc deschideri diferite pentru prinderea firelor. Alege varianta cu proba potrivită cablurilor înainte să printezi seria.
