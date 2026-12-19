# Teste físico temporário de persistência LittleFS

Este teste é somente para uma unidade de desenvolvimento. Ele não formata a
partição e só executa o bootstrap quando o StorageManager informa `FirstBoot`.

1. Habilite `CONFIG_PROXLOX_LITTLEFS_PERSISTENCE_TEST` em `idf.py menuconfig`,
   em **Prox-Lox LittleFS physical persistence test**.
2. Compile e grave a imagem pela extensão ESP-IDF no VS Code. Este procedimento
   não exige provisionar novamente o LittleFS.
3. A rotina só executa se o StorageManager informar `FirstBoot`. Nesse caso,
   procure o log de gravação e read-back bem-sucedidos:
   `Persistence test passed: preferences.json, groups.json, users.json written
   and read back; manually reboot to verify Loaded`.
4. Se o estado já for `Loaded`, a rotina é ignorada. Nesse caso, não espere o
   log `Persistence test passed` nem conclua que essa execução gravou os dados.
5. Após observar sucesso explícito da rotina, reinicie manualmente a placa e
   confirme `storage state=2` (`Loaded`). O endpoint `GET /api/groups` pode ser
   usado para conferir os dados demonstrativos.
6. Desabilite a opção de teste e grave a imagem normal antes de usar a placa
   fora do teste.

## Execução registrada no ESP32-C3

Com a opção habilitada, o firmware encontrou `storage state=2` (`Loaded`) e
ignorou a rotina. O log explícito `Persistence test passed` não foi observado.
Depois, a opção foi desabilitada, o firmware normal foi recompilado e gravado;
após reinicialização, o monitor informou novamente `storage state=2`, conexão
Wi-Fi e servidor HTTP iniciado. Isso comprova que o firmware normal carregou
dados persistidos após reboot, mas não demonstra que a rotina temporária tenha
escrito esses dados naquela execução.

Não apague NVS nem formate LittleFS para repetir o teste; investigue erros antes.
O grupo criado pela rotina demonstrativa tem `PERM_ALL`, então use apenas uma
unidade de teste sem atuador de fechadura conectado. A gravação/read-back pela
rotina continua pendente de observação física em uma unidade cujo estado inicial
seja `FirstBoot`.
