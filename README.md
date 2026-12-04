# Sistem distribuit pentru monitorizarea și avertizarea în timp real a obstacolelor utilizând STM32, FreeRTOS și CAN

Proiectul urmărește realizarea unui sistem distribuit pentru monitorizarea și avertizarea în timp real a unui obstacol. Sistemul utilizează două plăci de dezvoltare **Blue Pill**, fiecare cu microcontrolerul **STM32F103C8T6**, care rulează **FreeRTOS**. Primul nod realizează achiziția și prelucrarea datelor de la un senzor ultrasonic, iar al doilea monitorizează datele transmise și comandă elementele de avertizare. Comunicarea dintre cele două noduri se realizează prin protocolul **CAN**. Aplicația utilizează task-uri independente pentru procesarea în timp real și comunicație, sincronizate prin cozi de mesaje și semafoare. Sunt urmărite timpul de execuție, timpul de răspuns și latența comunicației dintre noduri.

## Randări

| Perspectivă | Față |
|:---:|:---:|
| ![Carcasa în perspectivă](04_Randari/01_Perspectiva.png) | ![Carcasa văzută din față](04_Randari/02_Fata.png) |
| **Senzor ultrasonic** | **Acces la interior** |
| ![Carcasa dinspre senzorul ultrasonic](04_Randari/03_Dinspre_sonar.png) | ![Acces la interiorul carcasei](04_Randari/04_Acces_interior.png) |
| **Cablaj** | **Comenzi** |
| ![Cablajul din interior](04_Randari/05_Cablaj.png) | ![Comenzile monitorului](04_Randari/06_Comenzi.png) |
| **Picioare** | **Capac interior** |
| ![Picioarele carcasei](04_Randari/07_Picioare.png) | ![Capacul interior](04_Randari/08_Capac_interior.png) |
| **Comenzi, vedere interioară** | **Alimentare USB-C** |
| ![Comenzile văzute din interior](04_Randari/09_Comenzi_interior.png) | ![Alimentarea USB-C](04_Randari/10_Alimentare_USB_C.png) |

<p align="center"><b>Port USB-C</b><br><img src="04_Randari/11_Port_USB_C.png" alt="Portul USB-C al carcasei" width="50%"></p>

## Produsul realizat

| Vedere dinspre senzor | Panoul operatorului |
|:---:|:---:|
| ![Produsul văzut dinspre senzorul ultrasonic](06_Fotografii/13_Senzor_vedere_oblica.jpg) | ![Panoul operatorului, cu afișajul OLED](06_Fotografii/14_OLED_vedere_oblica.jpg) |
| **Suportul plăcilor** | **Placa de prototipare** |
| ![Plăcile și suporturile din interior](06_Fotografii/09_Suport_placi.jpg) | ![Placa de prototipare și cablajul](06_Fotografii/20_Placa_prototipare.jpg) |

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
