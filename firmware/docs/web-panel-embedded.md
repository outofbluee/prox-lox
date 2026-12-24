# Web Panel embarcado

A hospedagem foi antecipada da Tarefa 7 para permitir a validação das APIs
das Tarefas 5 e 6 pelo próprio painel. O mesmo servidor HTTP entrega o painel
e a API no endereço do ESP32. Como o HTML usa a base relativa `/api`,
protocolo, host e porta coincidem e o navegador não precisa de CORS.

## Recursos e build

As fontes do painel ficam em [webpanel](../../webpanel). O Tabler
[`@tabler/core` 1.8.5](https://registry.npmjs.org/@tabler%2fcore/1.8.5) vem do
[pacote npm publicado](https://registry.npmjs.org/@tabler/core/-/core-1.8.5.tgz).
Os arquivos originais `dist/css/tabler.min.css` e `dist/js/tabler.min.js`
estão em [vendor/tabler](../../webpanel/vendor/tabler). A
[licença MIT](../../webpanel/vendor/tabler/LICENSE) veio do
[blob de licença do repositório oficial do Tabler](https://api.github.com/repos/tabler/tabler/git/blobs/aa69649cde83c2d6517ec2498a9c10f5bb3bf54c).
Os mapas de código são opcionais para depuração e ficam fora da imagem.

O [CMake de proxlox_api](../components/proxlox_api/CMakeLists.txt) declara um
arquivo gzip por recurso, com dependências no respectivo arquivo fonte e no
[gerador Python](../components/proxlox_api/tools/prepare_web_asset.py).
O gerador usa a biblioteca padrão, sem nome de arquivo e com timestamp zero
no cabeçalho gzip. Para a cópia embarcada, ele prefixa os caminhos do HTML
com `/assets/` e substitui a base da API em `js/config.js` por `/api`.
`target_add_binary_data()` incorpora cada gzip ao binário. Cada perfil gera
seus próprios artefatos dentro de seu diretório de build. O build usa os
arquivos locais do painel e não procura o Tabler na rede.

Para atualizar o painel, edite as fontes em `webpanel/` e recompile pela
extensão ESP-IDF no perfil escolhido. Um recurso novo precisa ser listado no
CMake e na tabela HTTP. Para atualizar o Tabler, substitua os dois arquivos
da distribuição local e revise a versão, a origem e a licença antes de
recompilar. Os arquivos gerados ficam no diretório de build. O firmware serve
os bytes gzip direto da flash e o navegador faz a descompressão.

Para desenvolver com o mock, execute `node mock-api/server.js` a partir da
raiz do repositório, sirva `webpanel/` por um servidor estático local e
configure `webpanel/js/config.js` com `http://localhost:3001/api`.
Essa configuração externa fica separada da versão gerada para o ESP32.

## Rotas estáticas

| Rota | Resposta |
|---|---|
| `GET /` | HTML do painel, `text/html; charset=utf-8` |
| `GET /assets/*` | Caminhos da tabela de recursos. CSS usa `text/css`, JS usa `text/javascript` e a licença usa `text/plain`, todos em UTF-8. Caminhos desconhecidos retornam 404. |

As respostas estáticas bem-sucedidas incluem `Content-Encoding: gzip`,
`Vary: Accept-Encoding` e `Cache-Control: no-cache`, para que o navegador
valide os recursos após uma atualização. A ausência de `Accept-Encoding`
permite gzip. Um cabeçalho presente que não aceite gzip, inclusive vazio ou
com `gzip;q=0`, recebe 406. Uma preferência explícita por gzip tem precedência
sobre `*`. O corpo de 406 é texto simples.

As duas rotas usam o servidor existente, com oito vagas de registro contando
as seis rotas REST. A rota de recursos atende uma lista de URLs fixas e não
faz acesso ao sistema de arquivos. O Wi-Fi e a inicialização do servidor seguem
as mesmas condições de prontidão do armazenamento da aplicação.
As oito vagas estão ocupadas. A Tarefa 6 precisa rever o limite de handlers
antes de registrar novas rotas.

## Espaço e validação física

A partição `factory` tem 1.572.864 bytes nos dois perfis. Os builds oficiais
ESP-IDF 5.5.2 passaram em ambos.

| Perfil | Binário | Conteúdo e validação |
|---|---:|---|
| ESP32-C3 | 1.178.832 bytes (1.151,20 KiB) | Imagem completa, com Wi-Fi, HTTP e os oito recursos gzip (179.760 bytes, incluindo a licença). Ocupa 74,95% da partição e deixa 394.032 bytes (384,80 KiB) livres. Gravação e funcionamento validados em placa. |
| ESP32-WROOM-32 | 288.448 bytes (281,69 KiB) | Build com SSID vazio. Wi-Fi, HTTP e painel ficaram fora da imagem final. A ocupação da aplicação completa e a validação física continuam pendentes. |

No C3, o painel e os recursos estáticos retornaram HTTP 200 com os MIME types
esperados e os cabeçalhos `Content-Encoding: gzip` e `Vary: Accept-Encoding`.
Todos os gzip passaram na descompressão e conferiram byte a byte com os
artefatos do build. Requisições com recursos desconhecidos retornaram 404.
Os testes de negociação confirmaram gzip quando o cabeçalho está ausente ou
permite a codificação e 406 quando a exclui, inclusive com `gzip;q=0`.

O Chrome automatizado abriu o painel com cache desabilitado e requisições
externas bloqueadas. O dashboard mostrou o dispositivo online, e a lista e os
detalhes de usuários exibiram corretamente as credenciais indisponíveis. As
requisições do painel usaram a origem do ESP32 e a base `/api`.

A regressão inicial dos seis GET da API passou no C3. Usuários e grupos vieram do
Permission Engine e `GET /api/users` retornou `credentials: null`. O teste de
Chrono-Pies cobriu a lista vazia. A serialização de um Chrono-Pie preenchido
ainda precisa de teste físico. Naquele teste, preferências e logs usavam dados
mockados.

No encerramento da Tarefa 5A, o build, a gravação no ESP32-C3, a resposta JSON
e a apresentação da leitura reduzida de preferências foram validados. A tela
mostra as preferências armazenadas de conexão web e modo. O SSID e a presença
de senha ficam indisponíveis até a leitura autorizada. A configuração de Wi-Fi
e HTTP no boot continua separada.

O firmware mantém `GET /api/logs` registrado e responde HTTP 503 com
`LOGS_AUTHENTICATION_UNAVAILABLE`. O usuário confirmou o envelope de erro e a
mensagem de indisponibilidade no painel. O dashboard usa o resultado da API
para os registros recentes e não exibe o contador fixo de acessos. Esse
comportamento do dashboard foi verificado em Node com DOM simulado. O mock
externo continua disponível. A leitura real permanece pendente, conforme o
[contrato RFID/API](rfid_api_integration_contract.md).

### Roteiro para reproduzir a validação

1. Selecione cada perfil na extensão ESP-IDF 5.5.2, confirme o Wi-Fi do
   ambiente de teste e compile. Confira o tamanho final da aplicação e a
   margem na partição `factory`.
2. Na unidade de teste, grave pela extensão e confirme no monitor o endereço
   IP e o início do servidor HTTP. Use o procedimento LittleFS existente
   para uma unidade ainda não provisionada.
3. Com o cliente na mesma rede local, bloqueie o acesso à internet e abra
   `http://<IP-do-ESP32>/` com o cache do navegador desabilitado. Na aba de
   rede, confira os recursos gzip, os MIME types, a ausência de requisições
   externas e as chamadas `/api` na mesma origem.
4. Confira 404 em `/assets/inexistente`, 406 em `/` com
   `Accept-Encoding: gzip;q=0` e o contrato das seis rotas REST.
