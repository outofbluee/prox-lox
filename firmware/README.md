# Prox-Lox — firmware e plano de desenvolvimento

Firmware em ESP-IDF 5.5.2 para ESP32-WROOM-32 como alvo principal e ESP32-C3
como alvo temporário de testes. O projeto contém uma API REST em
`esp_http_server`, o Permission Engine C++ e um adapter C entre o Engine e os
componentes do firmware.

## Estado do plano de sete tarefas

| Tarefa | Estado | Resultado / próximo passo |
|---|---|---|
| 1 | Concluída | Concluída conforme o plano; o escopo detalhado não está registrado nos documentos disponíveis. |
| 2 | Concluída | Concluída conforme o plano; o escopo detalhado não está registrado nos documentos disponíveis. |
| 3 | Concluída | Integração e inicialização segura do armazenamento LittleFS; provisionamento explícito e ciclo de manutenção documentados. |
| 4 | Concluída | Adapter C ampliado com snapshots de dados e wrappers de operações autorizadas do Permission Engine. Builds oficiais ESP-IDF 5.5.2 aprovados para ESP32 e ESP32-C3. |
| 5 | Em andamento | Integrar os endpoints de leitura aos dados reais. `/api/groups` e `/api/chrono-pies` já estão integrados. |
| 6 | Pendente | Não iniciada. |
| 7 | Pendente | Não iniciada. |

Os escopos detalhados das tarefas 1 e 2 e a divisão final das tarefas 6 e 7 não
estão registrados nos documentos de acompanhamento disponíveis. As linhas
acima não atribuem funcionalidades adicionais a essas etapas.

### Tarefa 5 — leitura da API

| Endpoint | Estado atual |
|---|---|
| `GET /api/groups` | Integrado ao snapshot do Permission Engine. |
| `GET /api/chrono-pies` | Integrado ao snapshot do Permission Engine. |
| `GET /api/users` | Pendente; ainda utiliza provider mock. |
| `GET /api/preferences` | Pendente; ainda utiliza provider mock. |
| `GET /api/logs` | Pendente; ainda utiliza provider mock. |
| `GET /api/device/status` | Pendente; resposta continua fixa. A inspeção dos indicadores de runtime foi feita, mas a implementação não começou. |

As leituras restantes precisam preservar os contratos JSON usados pelo frontend e
respeitar os limites de autorização do Engine. A autenticação por RFID e sessões
é um trabalho arquitetural separado e ainda não está implementado.

## RFID e sessões administrativas

O contrato está documentado em
[`docs/rfid_api_integration_contract.md`](docs/rfid_api_integration_contract.md).
Foram aprovadas a identificação por RFID, a autorização pelo Permission Engine
e a sessão administrativa temporária. O projeto ainda não implementa leitor ou
modelo de credenciais RFID, autenticação, criação/validação de sessão nem envio
do token pelo Web Panel.

O desenho aprovado admite uma única sessão por dispositivo, armazenada somente
em RAM, com expiração após 15 minutos de inatividade. O token deve ser aleatório,
imprevisível, independente do UUID e enviado pelo frontend como Bearer. O UUID
do ator deve vir da sessão validada, nunca de um campo enviado pelo navegador.

## Perfis e compilação

Os perfis independentes e o procedimento para alterná-los estão em
[`docs/build-targets.md`](docs/build-targets.md). Os builds oficiais ESP-IDF
5.5.2 para ambos os targets foram aprovados durante a Tarefa 4. A validação de
build não comprova por si só o funcionamento físico de todos os fluxos.

Os documentos do LittleFS estão em [`docs/`](docs/):

- [`littlefs-esp-idf.md`](docs/littlefs-esp-idf.md): integração e estado atual;
- [`littlefs-provisioning.md`](docs/littlefs-provisioning.md): provisionamento
  explícito e seguro;
- [`littlefs-persistence-test.md`](docs/littlefs-persistence-test.md): rotina
  temporária para validação física da persistência.
