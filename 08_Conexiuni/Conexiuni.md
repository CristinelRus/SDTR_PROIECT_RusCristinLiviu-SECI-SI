# Conexiuni

| Modul | STM1 | STM2 |
|---|---|---|
| HC-SR04 | TRIG → PA1, ECHO → PA8 | |
| SSD1306 I²C | | SCL → PB6, SDA → PB7 |
| Buton KY-004 | | Contact între PB12 și GND |
| Avertizor sonor activ | | S → PB5 |
| TJA1050 | TXD → PB9, RXD → PB8 | TXD → PB9, RXD → PB8 |

Alimentează OLED-ul la 3,3 V și păstrează masa comună. Verifică nivelurile de tensiune ale modulelor și pinilor înainte de conectare, în special ieșirile ECHO și RXD și intrarea S a avertizorului.

## Magistrala CAN

Cu două transceivere funcționale, leagă CANH la CANH și CANL la CANL, cu masă comună și o terminare de 120 Ω la fiecare capăt. Cu sistemul oprit, perechea terminată la ambele capete măsoară aproximativ 60 Ω între CANH și CANL. Pentru verificare, urmărește pe STM2 actualizarea distanței și creșterea contorului RX la pagina Legătură.

[Planșa PDF cu etichete pentru cabluri](STM32_CAN_Etichete.pdf)
