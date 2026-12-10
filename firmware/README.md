# Prox-Lox firmware

Firmware do projeto Prox-Lox, desenvolvido em C com ESP-IDF 5.5.2 para o
ESP32 clássico (ESP32-WROOM-32).

## Estrutura

- `main/firmware_main.c`: ponto de entrada `app_main()` do ESP-IDF.
- `components/proxlox_app/`: componente da aplicação, iniciado por
  `proxlox_app_start()`.

O ponto de entrada delega a inicialização ao componente `proxlox_app`, mantendo
a aplicação separada da integração com o ESP-IDF. Este estágio apenas registra
uma mensagem de inicialização; não configura Wi-Fi, servidor HTTP ou periféricos.

## Compilação

Ative o ambiente ESP-IDF 5.5.2 e execute, a partir desta pasta:

```sh
idf.py build
```

O target configurado no projeto é `esp32`.
