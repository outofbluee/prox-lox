# LittleFS no firmware ESP-IDF

## Estado atual

O backend LittleFS existente no Permission Engine é construído e associado ao
Engine pelo adapter C++. A montagem normal usa `LittleFS.begin(false, ...,
"spiffs")`: falhas não disparam formatação automática. O provisionamento inicial
é um caminho separado, explícito e autorizado por ID de uso único; seus passos e
limites estão em [`littlefs-provisioning.md`](littlefs-provisioning.md).

O `StorageManager` classifica a inicialização antes de o firmware liberar Wi-Fi
e API: três arquivos JSON ausentes representam `FirstBoot`; três arquivos
presentes e válidos representam `Loaded`; conjunto parcial, falha de leitura ou
dados inválidos resultam em `Failed`. Apenas `FirstBoot` e `Loaded` são estados
prontos. O ciclo de manutenção chama `tickStorage()` periodicamente pelo
adapter, compartilhando a sincronização do acesso ao Engine. Não há flush
periódico independente: o mecanismo de debounce do StorageManager trata a
persistência normal; `flushStorage()` é reservado para confirmação explícita,
como a rotina temporária documentada em
[`littlefs-persistence-test.md`](littlefs-persistence-test.md).

A API só pode ser iniciada quando o armazenamento está pronto e o Wi-Fi obteve
endereço IP. A aprovação de build não comprova montagem e persistência em uma
placa física; esses fluxos ainda precisam de validação de hardware.

## Partições por target

Os perfis mantêm tabelas distintas, ambas com tabela no offset `0x8000`:

| Perfil | Flash configurada/confirmada | Tabela | Partição LittleFS |
|---|---|---|---|
| ESP32-WROOM-32 principal | 4 MB | `partitions_esp32.csv` | `spiffs`, data/LittleFS, `0x190000`–`0x1D0000` (256 KiB) |
| ESP32-C3 Super Mini temporário | 4 MB, confirmada por `esptool.py flash_id` (XMC) | `partitions_esp32c3.csv` | `spiffs`, data/LittleFS, `0x190000`–`0x1D0000` (256 KiB) |

As duas tabelas reservam `0x180000` para a aplicação `factory`, além de NVS e
PHY. A capacidade LittleFS é uma decisão de dimensionamento para demonstração;
ela não representa limites de dados já impostos pelo Permission Engine. Os
arquivos CSV e `sdkconfig.esp32`/`sdkconfig.esp32c3` são a referência para os
valores efetivamente configurados.

## Dependências e responsabilidades

`LittleFsBackend` usa a API Arduino `LittleFS`, fornecida pela dependência
Arduino-ESP32, que por sua vez usa o componente `joltwallet/littlefs`. O label
`spiffs` é exigido pelo wrapper. O backend valida esse label e o subtipo LittleFS
antes do provisionamento explícito; a montagem normal não formata. A API REST
não acessa LittleFS diretamente: os dados persistidos pertencem ao
`StorageManager` e ao Permission Engine.

## Validação ainda necessária

- Confirmar em hardware a montagem normal nos perfis ESP32 e ESP32-C3.
- Em unidade de teste, confirmar provisionamento explícito e retorno a
  `FirstBoot`, sem executar formatação fora do procedimento autorizado.
- Usar a rotina temporária de persistência para gravar o conjunto demonstrativo,
  reiniciar manualmente e verificar `Loaded`.
- Confirmar que `Failed` bloqueia rede/API e que dados parciais ou inválidos não
  são tratados como base vazia válida.

Não considere os builds aprovados na Tarefa 4 como substitutos desses testes
físicos.
