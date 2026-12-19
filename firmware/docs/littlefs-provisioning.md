# Provisionamento inicial do LittleFS

## Operação normal

`CONFIG_PROXLOX_LITTLEFS_PROVISIONING_ID` tem valor padrão `0`. Nesse modo,
`LittleFsBackend::begin()` chama sempre `LittleFS.begin(false, "/littlefs", 10,
"spiffs")`. Uma falha de montagem é propagada ao Permission Engine; não há
formatação automática e Wi-Fi/API continuam bloqueados.

## Autorização explícita de uma tentativa

Use o provisionamento apenas para uma unidade nova ou quando a perda de todos
os dados da partição `spiffs` tiver sido autorizada. Uma falha de montagem pode
indicar corrupção; ela não é prova de que a partição esteja virgem.

1. No perfil que será usado, abra `idf.py menuconfig`.
2. Em **Prox-Lox LittleFS provisioning**, defina **One-time LittleFS
   provisioning authorization ID** com um valor hexadecimal não zero maior que
   o maior valor já consumido naquela unidade.
3. Compile e grave esse perfil de provisionamento e inicialize a placa.
4. O firmware grava primeiro o ID em NVS. Com essa autorização, tenta montar
   sem formatação. Se montar, não formata. Se falhar, valida que `spiffs` é uma
   partição de dados LittleFS, chama `esp_littlefs_format("spiffs")` e monta
   novamente com formatação automática desativada.
5. O `StorageManager` faz sua carga normal. Com os três JSON ausentes, o estado
   resultante é `FirstBoot`; qualquer outra inconsistência continua sendo
   `Failed`.
6. Depois de provisionar, volte o ID para `0`, compile e grave o perfil normal.

O adapter mantém em NVS um único high-water mark de 32 bits. Cada autorização
aceita precisa ser estritamente maior que esse valor; IDs iguais ou menores são
recusados, inclusive após reinicialização. O valor é gravado, confirmado e
relido antes de chamar a formatação. Falha de leitura, gravação, confirmação ou
falta de espaço bloqueia a formatação. O registro nunca é removido para liberar
espaço. Depois de consumir `0xFFFFFFFF`, não existe outro ID válido; o
provisionamento fica permanentemente fechado nessa unidade.

Na migração do mecanismo anterior, a presença do marcador legado `prov_id`
reserva todo o intervalo antigo de IDs (`1` a `0x7FFFFFFF`), porque o valor
anterior guardava apenas o último ID e não permite reconstruir o histórico. O
primeiro ID novo precisa ser pelo menos `0x80000000`. Se não houver marcador
legado, a sequência começa acima do high-water mark novo, inicialmente zero.
Não apague NVS para repetir o provisionamento: isso apagaria a proteção contra
reutilização. Use sempre um novo ID maior que o anterior.

O backend usa a API `esp_littlefs_format("spiffs")` do componente instalado e,
antes dela, confirma por tipo, subtipo e label que a partição existe como dados
LittleFS. A API da wrapper Arduino, `LittleFS.format()`, também delega para
`esp_littlefs_format(partitionLabel_)`; a chamada direta evita depender do estado
interno do label mantido pela wrapper. A operação não seleciona partição por
ordem nem formata NVS, aplicação ou flash inteira.

## Resultado físico registrado

Na placa ESP32-C3, o procedimento foi iniciado com provision ID `3`. O monitor
serial apresentou:

```text
LittleFS mounted; no format performed (provision ID=3)
```

Isso confirma que, nessa execução, a partição montou sem ser formatada. A
formatação explícita por `esp_littlefs_format("spiffs")` não foi executada e
validada fisicamente; não trate esse resultado como prova do caminho de
formatação. Depois, o ID foi retornado a `0` e o firmware normal foi recompilado
e gravado. No boot normal, o monitor informou `storage state=1` (`FirstBoot`),
seguido de conexão Wi-Fi e inicialização do servidor HTTP.

Os builds oficiais ESP-IDF 5.5.2 para ESP32 e ESP32-C3 foram aprovados pela
extensão oficial no VS Code após as implementações das Tarefas 3 e 4. Isso é
validação de compilação; o resultado físico de montagem descrito acima pertence
ao ESP32-C3. Não há confirmação física equivalente registrada para o
ESP32-WROOM-32.
