# Perfis de build do firmware

O firmware mantém configurações independentes para o ESP32-WROOM-32 principal
e para o ESP32-C3 temporário. A extensão ESP-IDF 2.3.0 lê os presets em
`CMakePresets.json` pela ação **ESP-IDF: Select Project Configuration**.

## Perfis

| Perfil | Target | Configuração | Diretório de build | Flash |
|---|---|---|---|---|
| `proxlox-esp32` | ESP32 clássico / WROOM-32 | `sdkconfig.esp32` | `build/esp32` | 4 MB |
| `proxlox-esp32c3` | ESP32-C3 Super Mini temporário | `sdkconfig.esp32c3` | `build/esp32c3` | 4 MB |

Cada preset define explicitamente `IDF_TARGET`, `SDKCONFIG` e seu diretório de
build. A flash física de 4 MB do ESP32-C3 foi confirmada por
`esptool.py flash_id` (XMC). A capacidade de 4 MB do ESP32-WROOM-32 também está
confirmada para a placa principal. O `sdkconfig.defaults` do projeto fornece
`CONFIG_FREERTOS_HZ=1000` para ambos os perfis.

Cada configuração seleciona sua própria tabela: `partitions_esp32.csv` ou
`partitions_esp32c3.csv`. Ambas usam offset `0x8000` e incluem `nvs`,
`phy_init`, `factory` de `0x180000` e `spiffs` LittleFS de `0x40000`. Preserve a
seleção correspondente ao target; não reutilize a tabela do outro perfil.

Os builds oficiais ESP-IDF 5.5.2 para ESP32 e ESP32-C3 foram aprovados na
Tarefa 4. Essa validação comprova compilação para os dois targets, mas não
substitui testes físicos dos fluxos de armazenamento, rede e API.

## Selecionar e verificar um perfil

1. Na extensão ESP-IDF, use **ESP-IDF: Select Project Configuration** e escolha
   o perfil correspondente à placa.
2. Antes de compilar, confira o perfil ativo na barra de status da extensão.
3. Após a configuração CMake, confirme no `CMakeCache.txt` que `IDF_TARGET` e
   `SDKCONFIG` apontam para os valores esperados. No
   `project_description.json`, confira `target`, `config_file` e `build_dir`.
4. Confira também `CONFIG_IDF_TARGET`, `CONFIG_ESPTOOLPY_FLASHSIZE` e a seleção
   da tabela no `sdkconfig` daquele perfil.

**Não utilizar Set Target para alternar entre os dois perfis preparados.**
Essa ação renomeia o `sdkconfig` selecionado para `.old` e gera uma nova
configuração para o target escolhido. Para alternar, selecione o outro Project
Configuration.

## Full Clean

Antes de **Full Clean**, confirme o perfil ativo. A limpeza deve atingir somente
o diretório de build daquele perfil. O comando do ESP-IDF remove o conteúdo do
diretório de build, mas mantém o arquivo `sdkconfig` selecionado.

## Histórico e observações

O backup externo `~/sdkconfig.prox-lox.esp32.backup` foi mantido intacto. Ele
está configurado para 2 MB e serviu apenas como referência; não foi usado como
configuração do perfil de 4 MB. O tamanho final da aplicação e as margens de
flash devem continuar sendo acompanhados em builds futuros.

Antes de abrir o editor Kconfig da extensão, confirme que ele está usando o
arquivo do preset ativo: `idf.sdkconfigFilePath` é uma opção de escopo do
workspace e o editor pode recorrer ao `sdkconfig` padrão da raiz.
