# Contrato de integração RFID, Permission Engine, API e Web Panel

## Objetivo e estado

Este documento registra as decisões aprovadas para autenticação administrativa por RFID e define os dados que precisam atravessar os módulos. Ele é um contrato arquitetural, não uma descrição de funcionalidades já implementadas.

Contexto: firmware ESP-IDF 5.5.2, ESP32 clássico como alvo principal, ESP32-C3 como alvo temporário de testes, `esp_http_server`, Permission Engine C++ e adapter C.

**A leitura RFID física, a resolução de credenciais e as sessões ainda não estão implementadas.** O modelo `User` do Engine contém UUID, nome, suspensão e memberships, mas não credenciais RFID. O adapter atual também não expõe resolução de credencial nem `authorizeDoorAction()` pela interface C.

## Progresso da integração API

A Tarefa 5A está encerrada. As etapas 5B (autenticação e sessões) e 5C
(leituras autorizadas e credenciais) continuam pendentes. A retomada começa
pela revisão do modelo de chaves, da persistência e do contrato JSON em
desenvolvimento pelo outro integrante. Consulte o [plano de trabalho](../README.md#ponto-de-retomada).

`GET /api/groups`, `GET /api/chrono-pies` e
`GET /api/users` consultam snapshots reais do Permission Engine.
`GET /api/preferences` usa uma leitura pública reduzida. `GET /api/logs`
está registrado e responde HTTP 503 até a leitura autenticada.
`GET /api/device/status` expõe `wifiConnected`, `ipAddress`,
`storageReady` e `httpServerStarted`. `ipAddress` fica vazio quando não há IP
IPv4 atual. O `status` é `online` somente quando Wi-Fi, IP, storage e servidor
HTTP estão disponíveis; caso contrário, é `offline`. Os builds oficiais ESP-IDF
5.5.2 para ESP32 e ESP32-C3 foram aprovados pela extensão oficial no VS Code.
O teste funcional no C3 retornou uma resposta como a seguinte, com o endereço
IP substituído por um valor de exemplo:

```json
{
  "success": true,
  "data": {
    "device": "Prox-Lox",
    "status": "online",
    "wifiConnected": true,
    "ipAddress": "192.0.2.10",
    "storageReady": true,
    "httpServerStarted": true
  }
}
```

A resposta funcional não é evidência de que o endpoint esteja autenticado. A
rota continua sem autenticação, e sua classificação de acesso ainda precisa ser
decidida.

As decisões de autenticação RFID e sessão descritas neste documento foram
aprovadas e ainda aguardam implementação. Atualmente, todos os endpoints estão
sem autenticação.

### Contrato temporário de credenciais em `GET /api/users`

A rota retorna UUID, nome, situação e vínculos reais. Cada vínculo contém o
grupo, o cargo, as permissões concedidas e negadas e a referência ao
Chrono-Pie. O snapshot pode retornar `data.users: []` quando o Engine estiver
pronto e a lista de usuários estiver vazia.

| Campo | Significado |
|---|---|
| `credentials: null` | Informações indisponíveis. O firmware usa este valor enquanto o Engine não oferecer um modelo de credenciais. |
| `credentials: []` | A fonte de credenciais confirmou que a lista está vazia. |
| `credentials: [...]` | Lista disponível. O Web Panel segue aceitando o formato de credencial do mock. |

O Web Panel distingue indisponibilidade de ausência confirmada na lista e nos
detalhes. A busca por identificador usa apenas credenciais disponíveis. Na
validação inicial da hospedagem, a regressão dos seis GET passou no C3 e o
Chrome confirmou a apresentação de
`credentials: null` para o usuário vindo do snapshot. O teste físico de
Chrono-Pies cobriu a lista vazia. A serialização com dados preenchidos continua
pendente. Os resultados do painel, incluindo o teste sem requisições externas,
estão no [guia de hospedagem](web-panel-embedded.md).

### Contrato temporário de `GET /api/preferences`

Enquanto a API aguarda sessões administrativas, o adapter expõe uma leitura
pública reduzida sob mutex. `s_web_connection` vem de
`isWebConnectionEnabled()`, e `current_mode` vem de `currentMode()`. A API
converte `lock mode` em `lock_mode` e `peace mode` em `peace_mode`. Preserva
`custom`, valores desconhecidos e a string vazia.

`network_ssid` e `network_password_configured` retornam `null` para indicar
informação indisponível. O painel também aceita o mock completo e distingue
SSID vazio e senha não configurada dos campos indisponíveis. Os valores reais
desta tela representam preferências armazenadas no Engine. A configuração
Wi-Fi usada no boot vem do build, e a aplicação inicia o servidor HTTP após
o armazenamento estar pronto e a estação obter IP. As preferências armazenadas
ainda não controlam diretamente esse fluxo.

`proxlox_permission_engine_get_preferences_authorized()` permanece disponível
para a integração futura com sessão administrativa, ator autenticado e
contexto temporal. A projeção pública não lê nem expõe a senha. A interface C
autorizada também exclui a senha bruta de sua saída. Engine ou storage
indisponível retorna HTTP 503 e falhas internas retornam HTTP 500.
O build, a gravação, a resposta JSON e a apresentação no Web Panel foram
validados no ESP32-C3.

### Indisponibilidade e contrato futuro de `GET /api/logs`

O firmware deixou de servir registros fictícios. A rota responde HTTP 503 com
`success: false`, `data: null` e `error.code: LOGS_AUTHENTICATION_UNAVAILABLE`.
O histórico e o dashboard mostram que a leitura depende da autenticação
administrativa. O mock externo continua disponível para desenvolvimento. O
dashboard usa o resultado do endpoint para os registros recentes. A contagem
fixa de acessos do dia foi removida.
O usuário confirmou o envelope de erro e a apresentação da indisponibilidade
no painel. As verificações do dashboard ocorreram em Node com DOM simulado.

A futura leitura deve usar `proxlox_permission_engine_read_logs_authorized()`
com identidade autenticada, permissão `logs.view` e contexto temporal
confiável. O limite inicial aprovado é de até 50 registros por resposta.
O envelope de sucesso terá `data.logs` e `error: null`. Uma lista vazia
representa uma consulta concluída sem registros na janela consultada.

| Campo | Formato e origem |
|---|---|
| `id` | String ou `null`. O modelo atual não possui identificador persistente do registro. |
| `timestamp` | String ISO 8601 em UTC ou `null` se o horário estiver indisponível. O painel também aceita os offsets do mock. |
| `event` | Código real do evento. `AUTH_GRANTED` representa a decisão de autorização. |
| `user_id` | Identificador real do ator ou `null`. O painel reconhece `system` e mantém o identificador quando não há nome na lista de usuários. |
| `credential_type` | String ou `null`. O modelo atual não registra esse campo. |
| `source_ipv4` | IPv4 válido ou `null`. |

O snapshot C e suas funções de consulta e liberação continuam disponíveis.
`ERR_AUTHORIZATION_OR_READ` agrega recusas e falhas de leitura reportadas
pelo Engine. A futura rota deve tratar esse retorno sem atribuir um motivo
específico. O contrato público fica restrito aos campos da tabela.

O StorageManager carrega o arquivo ativo `logs.ndjson`, ignora linhas inválidas,
acrescenta a fila em RAM e recorta os últimos registros na ordem de inserção.
A leitura atual ignora `logs.prev.ndjson` após a rotação e pode retornar sucesso
com a fila em RAM mesmo quando falha a leitura do arquivo ativo. Não há
deduplicação. Um append parcial seguido de nova tentativa pode repetir
registros, pois a fila só é limpa após um append bem-sucedido.

O limite de 50 reduz o snapshot e a resposta, mas o arquivo ativo ainda é
carregado inteiro e interpretado sob o mesmo mutex da manutenção do storage.
Também há consumo de RAM no vetor, no snapshot, nos buffers de consulta e no
JSON. A consulta autorizada registra `LOGS_ACCESSED` após coletar a janela.
Uma recusa registra `AUTH_DENIED`. Esses eventos podem alimentar a fila e
contribuir para novos flushes. Na integração, medir heap livre mínimo,
latência da resposta e tempo de retenção do mutex em placa, inclusive sob
rotação e com a fila de RAM cheia.

## Decisões aprovadas

| Tema | Decisão |
|---|---|
| Identidade | RFID identifica a credencial física. O firmware resolve a credencial para o UUID de um usuário cadastrado. |
| Autorização de painel | O Permission Engine verifica usuário, suspensão e permissão `system.configure` (`PERM_SYS_CONFIG`). Só um resultado confiável aprovado autoriza criar sessão. |
| UUID | A API nunca aceita UUID fornecido pelo navegador como identidade autenticada. O UUID do ator vem somente de uma sessão validada. |
| Quantidade de sessões | Uma sessão administrativa ativa por dispositivo. Nova autenticação válida substitui a anterior. |
| Token | Aleatório, imprevisível, independente do UUID e armazenado somente em RAM no firmware. |
| Expiração | Inicialmente 15 minutos sem atividade. Atividade autorizada renova a validade. |
| Encerramento | Expiração, revogação ou desativação física do painel encerra a sessão. |
| Transporte | O frontend envia o token em `Authorization: Bearer <token>`. |
| Proteção de rotas | A API exige sessão nos endpoints administrativos, incluindo `/api/groups` e `/api/chrono-pies`. |
| Confidencialidade | HTTP simples não protege token e conteúdo contra observação ou alteração na rede. HTTPS ou outra proteção adequada à rede de implantação precisa ser avaliada. |

## Fluxo de autenticação

1. O módulo RFID sinaliza uma credencial identificada. O identificador físico é encaminhado ao componente responsável pela resolução; não é tratado como UUID de usuário.
2. O resolvedor de credenciais procura a associação cadastrada e obtém o UUID do usuário. Associação inexistente resulta em recusa, sem criar sessão.
3. Um serviço confiável pede ao Permission Engine que autorize esse UUID para `PERM_SYS_CONFIG`, fornecendo o contexto temporal atual.
4. O Engine verifica se o usuário existe, não está suspenso e tem a permissão no contexto temporal. O método C++ existente mais próximo é `PermissionEngine::authorizeDoorAction(actorUuid, requiredPerm, now, nowMs, epochSec, source, srcIp)`, que retorna `AuthDecision` com `allowed`, `matchedGroupUuid` e `reason`.
5. Somente após `allowed == true`, a API cria o token aleatório e associa a sessão ao UUID retornado pelo resolvedor. A API não aceita do navegador um UUID para essa associação.
6. O token só é entregue ao frontend pelo mecanismo que o grupo aprovar para vincular a autenticação física àquela instância do Web Panel. Esse mecanismo ainda está pendente; não se deve expor o token por uma rota aberta ou associá-lo a um UUID enviado pelo browser. Depois de recebê-lo, o frontend o mantém temporariamente e envia o bearer token nas chamadas protegidas.

O método existente `authorizeDoorAction()` recebe um UUID já resolvido; ele **não** lê RFID nem associa identificadores RFID a usuários. Seu nome e seus eventos de auditoria têm origem na autorização de ações de acesso. A adequação de reutilizá-lo para autenticação administrativa deve ser confirmada pelo grupo. O adapter C atual não possui wrapper para esse método; não se deve presumir que a autenticação RFID já esteja acessível à API.

## Contrato de dados e eventos entre módulos

Os nomes abaixo descrevem mensagens conceituais necessárias à integração; não são tipos ou funções já presentes no repositório.

| Evento/resultado | Emissor → receptor | Dados mínimos | Regra |
|---|---|---|---|
| `CredentialIdentified` | RFID → resolvedor | Identificador lido e origem/leitor, se houver | Não contém UUID de ator fornecido pelo navegador. Política de retenção e exposição do identificador físico ainda precisa ser definida. |
| `CredentialResolved` | resolvedor → serviço de autenticação | Resultado da busca e UUID do usuário quando encontrado | UUID só é confiável se veio do cadastro de credenciais. O modelo desse cadastro ainda não existe no Engine. |
| `AuthenticationRequested` | serviço de autenticação → Engine | UUID resolvido, `PERM_SYS_CONFIG`, `ChronoPoint` e contexto de auditoria disponível | Sem credencial resolvida não se consulta autorização como se houvesse um usuário. |
| `AuthenticationResult` | Engine → API | `allowed`, motivo (`reason`) e grupo correspondente, quando aplicável | Recusa não cria nem substitui sessão. A API converte o resultado em resposta de autenticação sem expor detalhes internos desnecessários. |
| `SessionCreated` | API → mecanismo de entrega aprovado → frontend | Token opaco, independente do UUID | Emitido somente após autenticação aprovada; como o vínculo seguro entre leitura física e browser ainda não foi definido, esta entrega não está implementada. Token nunca é registrado em logs nem persistido no LittleFS. |
| `SessionValidated` | API → handler | UUID do ator obtido do registro RAM associado ao token | Nenhum parâmetro do request pode substituir esse UUID. |
| `SessionRevoked` | API/painel → gerenciador de sessão | Motivo/origem da revogação | Remove a sessão ativa do dispositivo; token deixa de ser aceito. |
| `PanelDeactivated` | controle físico → API/gerenciador | Evento confiável de desativação | Revoga a sessão. O sinal físico concreto ainda não foi escolhido. |

Para a chamada de autorização, `ChronoPoint` no Engine é composto por `valid`, dia da semana (domingo `0` até sábado `6`) e minuto desde meia-noite. Também existem parâmetros `nowMs`, `epochSec`, `source` e `srcIp` no método C++; o significado e a fonte de cada um devem ser definidos pelo serviço de autenticação. O adapter C não deve inventar horário, usuário ou origem.

## Contrato da sessão

- O firmware mantém no máximo uma associação ativa token → UUID de usuário, somente em RAM.
- A validade inicial é de 15 minutos desde a última atividade autorizada. A verificação de expiração ocorre antes de aceitar cada request protegido.
- Uma nova autenticação aprovada substitui a associação anterior. A substituição deve deixar o token anterior inválido.
- Expiração, revogação e desativação física removem a associação ativa.
- O token não deve aparecer em logs, respostas de erro, LittleFS ou NVS.
- O frontend deve enviar o token por `Authorization: Bearer`. O código atual de `webpanel/js/api.js` envia apenas `Accept: application/json`; ainda não há armazenamento nem envio de sessão.

## Proteção da API

No fluxo planejado, o handler HTTP obtém o UUID associado após validar o bearer token e sua expiração. Os handlers encaminham o UUID ao provider, que chama a operação autorizada adequada do adapter. Hoje, as requisições ainda não têm identidade de sessão configurada. A rota de status usa `user_ctx` para o callback de snapshot do dispositivo.

As consultas de preferências e logs já possuem funções C autorizadas que recebem `actor_uuid` e contexto temporal. As leituras de grupos, Chrono-Pies e usuários usam snapshots sem ator e sem autorização por operação. A proteção dessas rotas deve, no mínimo, exigir sessão válida na API. O grupo ainda precisa decidir como revalidar a autorização administrativa no Engine durante uma sessão ativa, especialmente depois de suspensão, alteração de grupo ou revogação de `system.configure`.

Na etapa acadêmica atual, `GET /api/users` disponibiliza dados reais sem
autenticação e sem verificação de `users.view`. A etapa de proteção deve exigir
sessão administrativa válida, obter o ator da sessão e verificar
`users.view` no Permission Engine antes de retornar a listagem.

As rotas administrativas existentes são `GET /api/users`, `/api/groups`, `/api/chrono-pies`, `/api/preferences` e `/api/logs`. A classificação de `/api/device/status` como pública ou protegida ainda precisa ser decidida. Hoje todos os handlers estão sem autenticação.

## Responsabilidades

| Módulo | Responsabilidade |
|---|---|
| RFID | Ler credencial física e emitir identificação confiável. Não autoriza permissões REST. |
| Resolvedor de credenciais | Associar identificador RFID cadastrado a usuário; componente/modelo ainda pendente. |
| Permission Engine | Verificar existência, suspensão e `PERM_SYS_CONFIG`; permanece autoridade da autorização. |
| Adapter C | Expor chamadas tipadas entre API e Engine, sincronizadas; ainda falta expor a autorização necessária ao fluxo RFID. |
| API | Receber resultado confiável, criar/substituir, validar, renovar e revogar sessão; validar bearer em rotas protegidas; obter UUID exclusivamente da sessão. |
| Web Panel | Iniciar autenticação pelo fluxo aprovado, manter token temporariamente e anexá-lo às requisições. Nunca escolher o UUID autenticado. |

## Segurança e limitações de transporte

O bearer token concede acesso enquanto a sessão é válida e deve ser tratado como segredo. TLS não está configurado pelo contrato atual: HTTP simples deixa token, UUID e dados administrativos expostos à observação e a ataques de intermediário na rede. Antes de implantação fora de uma rede de teste controlada, o grupo deve escolher HTTPS ou outra proteção que ofereça confidencialidade e integridade, e documentar provisionamento e confiança de certificados/chaves.

Também é necessário limitar tentativas repetidas de autenticação RFID. A política de contagem, janela de tempo, bloqueio, recuperação e auditoria ainda não foi aprovada. O mecanismo deve evitar registrar tokens e evitar expor identificadores RFID em logs comuns.

## Detalhes técnicos ainda pendentes

1. Modelo e armazenamento do cadastro RFID → UUID, responsáveis pelo ciclo de vida das credenciais e comportamento para credencial duplicada/revogada.
2. Interface entre leitor RFID, resolvedor, Engine e API; evento físico que indica credencial apresentada e sinal que desativa o painel.
3. Se `authorizeDoorAction(..., PERM_SYS_CONFIG, ...)` será reutilizado para autenticação administrativa ou se o Engine precisará de uma operação específica, sem duplicar regras de autorização.
4. Exposição dessa decisão pela interface C do adapter e formato de erros recusados.
5. Política de revalidação de permissões durante uma sessão ativa e classificação de acesso para `/api/device/status`.
6. Fonte e validade do relógio para `ChronoPoint`, `nowMs` e `epochSec`, incluindo comportamento quando horário não está sincronizado.
7. Algoritmo, tamanho e fonte criptograficamente segura do token; a fonte precisa ser verificada para o estado de inicialização e os targets ESP32/ESP32-C3.
8. Sincronização atômica de criação, substituição, expiração e revogação da única sessão sob requests concorrentes.
9. Definição precisa de “atividade autorizada” que renova os 15 minutos e se há ou não limite absoluto de duração. Nenhum limite absoluto foi aprovado.
10. Local temporário do token no Web Panel e comportamento após reload/fechamento; o cliente atual não envia `Authorization` nem possui fluxo de sessão.
11. Estratégia contra tentativas repetidas de autenticação e implantação de HTTPS/outra proteção de transporte.
12. Como associar a autenticação física ao browser correto e entregar o token sem criar uma rota de obtenção aberta ou confiar em UUID informado pelo cliente.

## Referências atuais no código

- `permission_engine/PermissionEngine.h` e `PermissionEngine.cpp`: `authorizeDoorAction()`, permissões e operações autorizadas.
- `permission_engine/AuthModels.h`: `User` sem campos de credencial RFID.
- `components/proxlox_permission_engine/include/permission_engine_adapter.h`: interface C atual; não contém wrapper C de `authorizeDoorAction()` nem uma entidade de sessão.
- `components/proxlox_api/src/routes/`: handlers REST atuais, registrados sem sessão.
- `webpanel/js/api.js`: cliente que atualmente não envia token de autenticação.
