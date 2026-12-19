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
| ESP32-WROOM-32 principal | 4 MB configurados; flash física não confirmada aqui | `partitions_esp32.csv` | `spiffs`, data/LittleFS, `0x190000`–`0x1D0000` (256 KiB) |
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

## Validação registrada

Os builds oficiais ESP-IDF 5.5.2 para ESP32 e ESP32-C3 passaram pela extensão
oficial no VS Code após as implementações das Tarefas 3 e 4. Essa aprovação é
de compilação; os resultados físicos abaixo são da placa ESP32-C3, não do
ESP32-WROOM-32.

No monitor serial do C3, a tabela de partições mostrou `spiffs` com subtipo
LittleFS (`0x83`), offset `0x190000` e tamanho `0x40000`. No procedimento de
provisionamento com ID `3`, foi observado:

```text
LittleFS mounted; no format performed (provision ID=3)
```

Portanto, esse boot montou a partição sem formatá-la; a chamada de formatação
explícita não foi validada fisicamente. Depois de zerar o ID e gravar o firmware
normal, o C3 informou `storage state=1` (`FirstBoot`), conectou-se ao Wi-Fi e
iniciou o servidor HTTP.

Na tentativa seguinte, a opção temporária de teste de persistência estava
habilitada, mas o firmware encontrou `storage state=2` (`Loaded`) e ignorou a
rotina. Mais tarde, com a opção desabilitada e o firmware normal recompilado e
gravado, a reinicialização informou novamente `storage state=2`, conexão Wi-Fi
e servidor HTTP iniciado. Isso confirma que o firmware normal carregou dados
persistidos após reboot; não comprova que a rotina temporária tenha gravado esses
dados naquela execução. O histórico da rotina está em
[`littlefs-persistence-test.md`](littlefs-persistence-test.md).

## Pendências físicas

- Repetir as validações de montagem, estados e inicialização de rede/API no
  ESP32-WROOM-32; não há confirmação física desse target registrada.
- Testar explicitamente a formatação autorizada em unidade descartável. Até
  agora a evidência do C3 confirma montagem sem formatação, não a formatação.
- Exercitar em hardware os casos `Failed` (arquivos parciais/inválidos ou erro
  de leitura) e confirmar o bloqueio de Wi-Fi/API.
- Se necessário, executar a rotina temporária em uma unidade que esteja
  realmente em `FirstBoot` para observar o log de gravação e read-back. Isso não
  foi observado na tentativa registrada.
