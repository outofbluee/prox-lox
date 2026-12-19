# Teste físico temporário de persistência LittleFS

Este teste é somente para uma unidade de desenvolvimento. Ele não formata a
partição e só executa o bootstrap quando o StorageManager informa `FirstBoot`.

1. Habilite `CONFIG_PROXLOX_LITTLEFS_PERSISTENCE_TEST` em `idf.py menuconfig`,
   em **Prox-Lox LittleFS physical persistence test**.
2. Compile e grave a imagem pela extensão ESP-IDF no VS Code. Este procedimento
   não exige provisionar novamente o LittleFS.
3. No primeiro boot com a opção habilitada, procure os logs de início do teste
   e:
   `Persistence test passed: preferences.json, groups.json, users.json written
   and read back; manually reboot to verify Loaded`.
4. Reinicie manualmente a placa. O próximo boot deve registrar
   `storage state=2` (`Loaded`). O endpoint `GET /api/groups` deve mostrar
   `Administrador` e o cargo `root`.
5. Desabilite a opção de teste e grave a imagem normal antes de usar a placa
   fora do teste.

Se o storage estiver em `Loaded`, a rotina é ignorada. Em `Failed` ou falha na
gravação/read-back, o firmware não inicia Wi-Fi nem a API. Não apague NVS nem
formate LittleFS para repetir o teste; investigue o erro primeiro. O grupo de
demonstração tem `PERM_ALL`, então use apenas uma unidade de teste sem atuador
de fechadura conectado.
