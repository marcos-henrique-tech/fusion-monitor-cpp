# NyFusion Monitor — Protocolo Mobile (LAN) · versão 1

> Especificação do canal entre o **NyFusion Monitor** (desktop, Windows/Linux/macOS) e o
> **app mobile** (Android/iOS/tablet) que exibe as métricas em tempo real.
> Texto em português; **identificadores, nomes de campos, códigos e valores JSON estão
> em inglês** e devem ser usados exatamente como escritos.
>
> | Item | Valor |
> |---|---|
> | Protocolo (`protocol`) | **1** |
> | Schema do snapshot (`schema`) | **1** |
> | Transporte | WebSocket (RFC 6455), frames de **texto** UTF-8, JSON |
> | Endpoint | `ws://<host>:<port>/nyfm` |
> | Porta padrão | **47800** (o desktop tenta 47800–47809 se estiver ocupada) |
> | Subprotocolo (opcional) | `nyfm.v1` |
> | Descoberta | mDNS/DNS-SD `_nyfusion._tcp.local` · QR code · IP manual |
> | Versão do app desktop que implementa | 0.12.0 Alpha |

## Sumário

1. [Visão geral](#1-visão-geral)
2. [Modelo de segurança](#2-modelo-de-segurança)
3. [Descoberta do desktop](#3-descoberta-do-desktop)
4. [Endpoint, URL e limites](#4-endpoint-url-e-limites)
5. [QR code e PIN](#5-qr-code-e-pin)
6. [Ciclo de vida da conexão](#6-ciclo-de-vida-da-conexão)
7. [Mensagens](#7-mensagens)
8. [Erros e códigos de fechamento](#8-erros-e-códigos-de-fechamento)
9. [Intervalo de amostragem](#9-intervalo-de-amostragem)
10. [Schema `MetricsSnapshot` v1](#10-schema-metricssnapshot-v1)
11. [Versionamento e compatibilidade](#11-versionamento-e-compatibilidade)
12. [Cenários e comportamento esperado](#12-cenários-e-comportamento-esperado)
13. [Fluxo completo passo a passo](#13-fluxo-completo-passo-a-passo)
14. [Notas para a implementação mobile](#14-notas-para-a-implementação-mobile)
15. [Lado desktop: ligar, parear, firewall](#15-lado-desktop-ligar-parear-firewall)
16. [Plataformas: o que é Windows-only e o que é compartilhado](#16-plataformas-o-que-é-windows-only-e-o-que-é-compartilhado)
17. [Limitações conhecidas](#17-limitações-conhecidas)
18. [Como o protocolo foi verificado](#18-como-o-protocolo-foi-verificado)
19. [Changelog](#19-changelog)

---

## 1. Visão geral

O desktop coleta CPU, GPU, memória e métricas de frame (FPS/frametime do jogo em
primeiro plano) e, a cada amostra, publica um **snapshot** JSON. O app mobile:

1. encontra o desktop na rede local (mDNS, QR ou IP digitado);
2. conecta por WebSocket em `ws://<host>:<port>/nyfm`;
3. **pareia uma vez** (QR com código de uso único **ou** PIN de 6 dígitos) e recebe um
   **token de dispositivo**;
4. nas próximas vezes **autentica com o token**;
5. escolhe o intervalo de atualização (0,5 / 0,75 / 1 / 1,5 / 2 s);
6. recebe um `snapshot` por amostra, empurrado pelo desktop.

```
 ┌──────────── Desktop (NyFusion Monitor) ─────────────┐          ┌──── App mobile ────┐
 │ MonitorRuntime ── coleta hw (QTimer = intervalo)    │          │                    │
 │      │            FPS/frametime (PresentMon/ETW)    │  Wi-Fi   │  descoberta (mDNS) │
 │      ▼                                              │  LAN     │  ou QR / IP manual │
 │ MetricsHub ── IMetricsPublisher ── MobileServer ────┼─────────►│  WebSocket client  │
 │                                    (WebSocket,      │ ws://…   │  pareamento/token  │
 │                                     pareamento,     │ /nyfm    │  render dos dados  │
 │                                     mDNS)           │◄─────────┤  setInterval, ping │
 └─────────────────────────────────────────────────────┘          └────────────────────┘
```

- O servidor sobe junto com o processo do desktop, inclusive nos modos `--background`
  (só ícone na bandeja) e `--headless` (sem janela nem bandeja). A janela principal não
  precisa estar aberta.
- **O intervalo é real**: o desktop muda a frequência da coleta de hardware e da leitura
  de FPS/frametime; não é só um limitador de envio (ver [§9](#9-intervalo-de-amostragem)).
- Custo: sem cliente autenticado o servidor não serializa nada (custo ~zero); com
  cliente, um snapshot (~1,9 KB) é serializado **uma vez por amostra** e enviado a todos.
  Não há threads novas nem laços ativos.

## 2. Modelo de segurança

| Aspecto | Regra |
|---|---|
| Alcance | **Somente rede local.** Pares aceitos: `10.0.0.0/8`, `172.16.0.0/12`, `192.168.0.0/16`, `169.254.0.0/16` (link-local), `127.0.0.0/8`, `::1`, `fe80::/10`, `fc00::/7` (inclui IPv4 mapeado em IPv6). Qualquer outro endereço tem o TCP fechado antes do handshake. |
| Exposição | Sem UPnP, sem NAT-PMP, sem port forwarding, sem relay/nuvem. O desktop **não cria regras de firewall** sozinho ([§15.4](#154-firewall-do-windows)). |
| Autenticação | Toda conexão começa **não autenticada**. Só `hello`, `ping`, `pong`, `pair` e `auth` são aceitos antes da autenticação; qualquer outra mensagem fecha a conexão (`NOT_AUTHENTICATED`, close `4401`). Sem autenticar em **10 s** → close `4408`. |
| Pareamento | Só funciona enquanto a **janela de pareamento** estiver aberta no desktop (tela "Conectar celular" visível, ou `--pair`). Dura **5 min**, é de **uso único** (fecha no primeiro pareamento bem-sucedido) e fecha após **5 tentativas erradas** no total. Cada conexão pode errar no máximo **3** vezes. |
| Segredos de pareamento | PIN de 6 dígitos e código de 128 bits (base64url, 22 caracteres), gerados com RNG do sistema a cada abertura da janela. |
| Token do dispositivo | 256 bits aleatórios (base64url, 43 caracteres), entregue **uma única vez** em `authOk` do pareamento. O desktop guarda **apenas o SHA-256** (comparação em tempo constante). |
| Vida útil do token | Não expira enquanto for usado; **expira após 90 dias sem uso** (o dispositivo é removido). Pode ser revogado a qualquer momento no desktop ("Remover"/"Remover todos") ou pelo próprio app (`unpair`). |
| Revogação em sessão | Se o dispositivo for removido no desktop enquanto conectado: `error` `DEVICE_REVOKED` + close `4403`. |
| Transporte | **Sem TLS** (`ws://`, não `wss://`). Na LAN doméstica isso é aceitável para métricas de hardware, mas um atacante na mesma rede consegue ler os snapshots e capturar o token. Ver [§17](#17-limitações-conhecidas). |
| Limites anti-abuso | Máx. 8 sockets simultâneos (inclui não autenticados), máx. **4 dispositivos autenticados**, mensagem do cliente ≤ 64 KiB, cabeçalho HTTP ≤ 8 KiB, handshake em ≤ 5 s, ≤ 20 mensagens/s por conexão. |

**O que o app deve guardar após parear:** `serverId`, `deviceId`, `token`, o último
host/porta que funcionou e o nome do PC. Guarde o token em armazenamento seguro
(Android Keystore/EncryptedSharedPreferences, iOS Keychain).

## 3. Descoberta do desktop

Três caminhos, em ordem de preferência para a **primeira** conexão:

1. **QR code** (recomendado): contém hosts, porta, caminho e o código de pareamento ([§5](#5-qr-code-e-pin)).
2. **mDNS/DNS-SD**: lista os PCs na rede; o usuário escolhe um e digita o PIN.
3. **Manual**: o usuário digita `IP:porta` (mostrados na tela do desktop) e o PIN.

Para **reconexões**, use o último host que funcionou; se falhar, procure por mDNS o
mesmo `serverId` (TXT `id`) — o IP do PC pode ter mudado (DHCP).

### 3.1 Serviço DNS-SD

| Item | Valor |
|---|---|
| Tipo de serviço | `_nyfusion._tcp` (domínio `local.`) |
| Nome da instância | `NyFusion Monitor (<NOME-DO-PC>)` — ex.: `NyFusion Monitor (DRAGON)` |
| Host (SRV) | `<NOME-DO-PC>.local` — ex.: `DRAGON.local` |
| Porta (SRV) | porta real do servidor (47800 por padrão) |

### 3.2 TXT records

| Chave | Exemplo | Significado |
|---|---|---|
| `app` | `nyfm` | Identifica o NyFusion Monitor. Ignore serviços sem `app=nyfm`. |
| `ver` | `0.12.0 Alpha` | Versão do app desktop (informativo). |
| `proto` | `1` | Versão do protocolo. Se maior que a suportada pelo app, avise o usuário. |
| `schema` | `1` | Versão do schema do snapshot. |
| `path` | `/nyfm` | Caminho do WebSocket. |
| `id` | `af9cce06-09c0-4e93-9ab4-3696acd96c4e` | `serverId`: UUID estável do desktop (sobrevive a troca de IP/porta). |
| `name` | `DRAGON` | Nome curto do PC para exibir. |
| `hosts` | `192.168.0.30` | IPs IPv4 de LAN já filtrados (sem adaptadores virtuais), separados por vírgula. **Prefira estes** ao endereço resolvido de `<pc>.local`. |

> **Importante — adaptadores virtuais:** no Windows com Hyper-V/WSL, o nome
> `<pc>.local` pode resolver também para IPs de adaptadores virtuais (`vEthernet`,
> ex.: `172.27.16.1`) que o celular não alcança. Por isso: tente os IPs de `hosts`
> primeiro, depois todos os endereços resolvidos, com timeout curto (~1,5 s) por
> tentativa, e fique com o primeiro que completar o handshake e enviar `hello` com o
> `serverId` esperado.

Quando o desktop roda com `--mobile-bind <ip>` (uso de teste), **não há anúncio mDNS**.
Em Linux o anúncio ainda não está implementado ([§16](#16-plataformas-o-que-é-windows-only-e-o-que-é-compartilhado)):
use QR ou IP manual. No macOS o anúncio usa `DNSServiceRegister` (`dns_sd.h` / Bonjour).

## 4. Endpoint, URL e limites

```
ws://<host>:<port>/nyfm
```

- `<host>`: IPv4 da LAN (ex.: `192.168.0.30`), `<pc>.local`, ou IPv6 entre colchetes.
- `<port>`: 47800 por padrão; se ocupada, 47801…47809. Configurável no desktop com
  `--mobile-port`. **Nunca assuma a porta**: use a do mDNS/QR/tela.
- Caminho: exatamente `/nyfm` (query string é ignorada). Outro caminho → HTTP `404`.
- Handshake: `GET` com `Upgrade: websocket`, `Sec-WebSocket-Version: 13`. Método errado
  → `405`; sem upgrade → `426`; cabeçalho grande demais → `431`.
- Subprotocolo: o cliente **pode** pedir `Sec-WebSocket-Protocol: nyfm.v1`; o servidor
  ecoa `nyfm.v1` se pedido. Não é obrigatório.
- Somente frames de **texto** (UTF-8 válido). Frame binário → close `1003`; UTF-8
  inválido → `1007`; mensagem > 64 KiB → `1009`. Frames do cliente devem ser
  mascarados (todas as bibliotecas fazem isso).
- O servidor envia um **`ping` JSON** da aplicação a cada 15 s (e responde `pong` ao
  `ping` do cliente). Não envia frames de controle RFC 6455 (opcode 0x9): alguns
  clientes antigos (Android 4.x) encerram a ligação ao recebê-los. O cliente deve
  responder com `pong` (ou enviar outro tráfego) em menos de 45 s. Sem nenhum tráfego
  **recebido** do cliente por 45 s a conexão é derrubada; envio do servidor
  (snapshots, `ping` JSON, etc.) **não** renova esse prazo.
- Cliente lento: se mais de 512 KiB estiverem pendentes de envio para um cliente, os
  snapshots novos são **descartados** para ele (o `seq` pula) até ele voltar a ler.

## 5. QR code e PIN

### 5.1 Conteúdo do QR

O QR code mostrado no desktop contém **um JSON compacto** (texto UTF-8, correção de
erro M). Exemplo real (quebrado em linhas só para leitura):

```json
{"app":"nyfm","code":"qNeSRlyOPTNq7bIUuC5NEw","exp":1796010607382,
 "hosts":["192.168.0.30","DRAGON.local"],"name":"DRAGON","path":"/nyfm",
 "port":47800,"serverId":"af9cce06-09c0-4e93-9ab4-3696acd96c4e","v":1}
```

| Campo | Tipo | Descrição |
|---|---|---|
| `v` | int | Versão do formato do QR. Hoje `1`. Rejeite valores desconhecidos com mensagem amigável. |
| `app` | string | Sempre `"nyfm"`. Valide antes de usar o resto. |
| `name` | string | Nome do PC para exibir. |
| `serverId` | string (UUID) | Identidade estável do desktop. Deve coincidir com o `serverId` do `hello`. |
| `hosts` | string[] | Endereços para tentar **em ordem**: IPv4 de LAN filtrados e, por último, `<pc>.local`. |
| `port` | int | Porta do WebSocket. |
| `path` | string | Caminho do WebSocket (`/nyfm`). |
| `code` | string | Código de pareamento de uso único (base64url, 22 chars). Use em `pair` com `method:"code"`. |
| `exp` | int (ms Unix UTC) | Quando o código expira. Se `exp` já passou, peça ao usuário para gerar novo código. |

A ordem das chaves não é garantida; campos desconhecidos devem ser ignorados.

### 5.2 PIN

O PIN tem **6 dígitos** (`"000000"`–`"999999"`, envie como **string**, com zeros à
esquerda). A tela do desktop mostra `248 913`; o app deve aceitar com ou sem espaço e
enviar `"248913"`. O PIN e o código do QR são válidos ao mesmo tempo, mudam juntos
("Gerar novo código") e ambos deixam de valer quando a janela de pareamento fecha.

## 6. Ciclo de vida da conexão

```
  TCP + handshake WS
          │
          ▼
  ┌──────────────┐   servidor envia "hello" imediatamente
  │ CONNECTED    │──────────────────────────────────────────┐
  │ (não autent.)│  cliente: hello? (opcional), ping        │ 10 s sem autenticar
  └──────┬───────┘                                          ▼
         │ pair{pin|code} ok  ou  auth{token} ok      error NOT_AUTHENTICATED
         ▼                                            + close 4408
  ┌──────────────┐  servidor: authOk → snapshot imediato
  │ AUTHENTICATED│  → snapshot a cada amostra (push)
  │              │  cliente: setInterval, getSnapshot, ping, unpair
  └──────┬───────┘
         │ unpair / revogado / substituído / desktop fechando / rede caiu
         ▼
      CLOSED
```

Regras gerais:

- O servidor **sempre fala primeiro** (`hello`). O cliente não precisa esperar o
  `hello` para mandar `pair`/`auth`, mas deve lê-lo para validar `protocol` e `serverId`.
- Depois de `authOk` o servidor envia **um snapshot imediato** (o último disponível) e
  depois um por amostra.
- Mensagens são independentes: o cliente deve tratar mensagens de qualquer tipo a
  qualquer momento (ex.: um `snapshot` pode chegar entre um `setInterval` e seu `intervalAck`).

## 7. Mensagens

### 7.1 Regras do envelope

- Cada mensagem é **um objeto JSON** num frame de texto, com o campo obrigatório
  `"type"` (string, sensível a maiúsculas).
- Campo opcional **`id`** (string ou número) nas requisições do cliente: quando
  presente, o servidor o **ecoa** na resposta correspondente (`intervalAck`, `pong`,
  `snapshot` de `getSnapshot`, `error`). Use para casar requisição/resposta.
- **Campos desconhecidos devem ser ignorados** pelos dois lados (permite evolução sem
  quebrar). Tipos de mensagem desconhecidos vindos do servidor também devem ser ignorados.
- Mensagem que não é objeto JSON → `error` `BAD_MESSAGE` (não fatal). Tipo desconhecido
  vindo do cliente → `BAD_MESSAGE` (não fatal).
- Timestamps são **inteiros em milissegundos Unix UTC** (`ts`, `serverTs`, `exp`).

### 7.2 Resumo

| Direção | `type` | Quando | Resposta |
|---|---|---|---|
| S→C | `hello` | logo após o handshake | — |
| C→S | `hello` | opcional, identifica o app | nenhuma (ou `UNSUPPORTED_PROTOCOL`) |
| C→S | `pair` | primeiro uso (PIN ou código do QR) | `authOk` ou `error` |
| C→S | `auth` | reconexão com token | `authOk` ou `error` |
| S→C | `authOk` | autenticado | — |
| S→C | `snapshot` | a cada amostra (push) e em resposta a `getSnapshot` | — |
| C→S | `setInterval` | pedir intervalo | `intervalAck` ou `error` `INVALID_INTERVAL` |
| S→C | `intervalChanged` | intervalo efetivo mudou por outro motivo | — |
| C→S | `getSnapshot` | pedir o snapshot atual | `snapshot` com `id` |
| C→S | `ping` | medir latência / keep-alive de aplicação | `pong` |
| S→C | `ping` | keep-alive da aplicação a cada 15 s | `pong` (o cliente deve responder) |
| S→C | `pong` | resposta ao `ping` do cliente | — |
| C→S | `pong` | resposta ao `ping` do servidor | nenhuma |
| C→S | `unpair` | o app quer ser esquecido | `unpaired` + close `1000` |
| S→C | `error` | erro | — (se `fatal`, a conexão fecha em seguida) |
| S→C | `bye` | desktop parando o servidor | close `1001` em seguida |

### 7.3 `hello` (servidor → cliente)

Enviado assim que o WebSocket abre.

```json
{"type":"hello","protocol":1,"schema":1,"app":"NyFusion Monitor","appVersion":"0.12.0 Alpha",
 "machine":"DRAGON","serverId":"af9cce06-09c0-4e93-9ab4-3696acd96c4e",
 "auth":["token","pin","code"],"pairingOpen":false,
 "intervalsMs":[500,750,1000,1500,2000],"defaultIntervalMs":1000,"currentIntervalMs":1000,
 "authTimeoutMs":10000}
```

| Campo | Tipo | Descrição |
|---|---|---|
| `protocol` | int | Versão do protocolo do servidor (hoje 1). |
| `schema` | int | Versão do schema do snapshot (hoje 1). |
| `app`, `appVersion` | string | Nome e versão do desktop. |
| `machine` | string | Nome do PC. |
| `serverId` | string | UUID estável do desktop. Compare com o salvo/QR para não falar com o PC errado. |
| `auth` | string[] | Métodos aceitos: `token`, `pin`, `code`. |
| `pairingOpen` | bool | Se a janela de pareamento está aberta **agora**. Se `false`, `pair` vai falhar com `PAIRING_CLOSED` — oriente o usuário a abrir "Conectar celular" no PC. |
| `intervalsMs` | int[] | Intervalos permitidos (ms). |
| `defaultIntervalMs` | int | Padrão do desktop (1000). |
| `currentIntervalMs` | int | Intervalo efetivo neste momento. |
| `authTimeoutMs` | int | Prazo para autenticar (10000). |

### 7.4 `hello` (cliente → servidor) — opcional

```json
{"type":"hello","protocol":1,"client":"NyFusion Mobile","clientVersion":"1.0.0"}
```

`client` (≤ 64 chars) aparece em logs futuros. Se `protocol` vier e for diferente de 1:
`error` `UNSUPPORTED_PROTOCOL` (fatal, close `4406`). Sem resposta em caso de sucesso.

### 7.5 `pair` (cliente → servidor)

Por **código do QR**:

```json
{"type":"pair","method":"code","code":"qNeSRlyOPTNq7bIUuC5NEw","deviceName":"Pixel 8 do Marcos"}
```

Por **PIN**:

```json
{"type":"pair","method":"pin","pin":"248913","deviceName":"iPad da sala"}
```

| Campo | Tipo | Obrigatório | Descrição |
|---|---|---|---|
| `method` | `"code"` \| `"pin"` | sim | Outro valor → `BAD_MESSAGE` (não fatal). |
| `code` | string | se `method=code` | Código do QR. |
| `pin` | string | se `method=pin` | 6 dígitos, como string. |
| `deviceName` | string | recomendado | Nome exibido no desktop (cortado em 64 chars; vazio vira "Dispositivo"). |

Respostas possíveis: `authOk` (com `token`) · `PAIRING_CLOSED` (não fatal) ·
`PAIRING_FAILED` (não fatal; **fatal** na 3ª falha da conexão ou quando a janela fecha
por excesso de tentativas) · `ALREADY_AUTHENTICATED` (não fatal) · `TOO_MANY_CLIENTS`.

### 7.6 `auth` (cliente → servidor)

```json
{"type":"auth","method":"token","deviceId":"fcd68932-c6a2-4f79-8c79-89bd0561138c",
 "token":"dzmGAwa4KX2JyjLFANU1bZbOfb8rm7wCvm7FlHpdeB8"}
```

`method` pode ser omitido (padrão `"token"`). Falha → `AUTH_FAILED` (fatal, close
`4401`): o dispositivo foi removido, o token expirou (90 dias sem uso) ou o desktop é
outro. **Apague as credenciais salvas e volte ao pareamento.**

### 7.7 `authOk` (servidor → cliente)

```json
{"type":"authOk","deviceId":"fcd68932-c6a2-4f79-8c79-89bd0561138c","deviceName":"Celular B",
 "newPairing":true,"token":"dzmGAwa4KX2JyjLFANU1bZbOfb8rm7wCvm7FlHpdeB8",
 "serverId":"af9cce06-09c0-4e93-9ab4-3696acd96c4e","intervalMs":1000,
 "intervalsMs":[500,750,1000,1500,2000]}
```

| Campo | Tipo | Descrição |
|---|---|---|
| `deviceId` | string (UUID) | Identidade deste dispositivo no desktop. Guarde. |
| `deviceName` | string | Nome registrado. |
| `newPairing` | bool | `true` após `pair`; `false` após `auth`. |
| `token` | string | **Só quando `newPairing=true`.** Guarde com segurança; não é reenviado. |
| `serverId` | string | UUID do desktop. Guarde junto com o token. |
| `intervalMs` | int | Intervalo efetivo atual. |
| `intervalsMs` | int[] | Intervalos permitidos. |

Logo depois chega um `snapshot`. Se o mesmo `deviceId` já tinha outra conexão aberta,
a antiga é fechada com `4409` (substituída).

### 7.8 `snapshot` (servidor → cliente)

```json
{"type":"snapshot","intervalMs":1000,"data":{ …MetricsSnapshot v1… }}
```

Em resposta a `getSnapshot` com `id`: `{"type":"snapshot","intervalMs":1000,"id":"g1","data":{…}}`.

| Campo | Tipo | Descrição |
|---|---|---|
| `intervalMs` | int | Intervalo efetivo **no momento do envio** (fonte da verdade para a UI). |
| `id` | string \| number | Só em respostas a `getSnapshot` que tinham `id`. |
| `data` | objeto | O `MetricsSnapshot` ([§10](#10-schema-metricssnapshot-v1)). |

### 7.9 `setInterval` (cliente → servidor) e `intervalAck`

```json
{"type":"setInterval","intervalMs":500,"id":"req-7"}
```

```json
{"type":"intervalAck","id":"req-7","requestedMs":500,"effectiveMs":500}
```

- `intervalMs` deve ser **exatamente** um de `intervalsMs` (número inteiro JSON).
  `600`, `1000.5` ou `"1000"` (string) → `error` `INVALID_INTERVAL` (**não fatal**, com
  `intervalsMs` e o `id`).
- `effectiveMs` pode ser **menor** que `requestedMs` se outro dispositivo pediu um
  intervalo mais rápido ([§9](#9-intervalo-de-amostragem)).
- O pedido vale enquanto a conexão durar. Ao reconectar, envie `setInterval` de novo.

### 7.10 `intervalChanged` (servidor → cliente)

```json
{"type":"intervalChanged","effectiveMs":2000,"reason":"client-disconnected"}
```

Enviado a todos os autenticados quando o intervalo efetivo muda por causa de **outro**
cliente. `reason`: `"client-request"` (alguém pediu) ou `"client-disconnected"`
(alguém saiu/foi removido). Novos valores de `reason` podem surgir: trate como texto.

### 7.11 `getSnapshot` (cliente → servidor)

```json
{"type":"getSnapshot","id":"g1"}
```

Resposta: `snapshot` com o mesmo `id` contendo o último snapshot do desktop (não força
uma coleta nova). Útil ao voltar do background.

### 7.12 `ping` / `pong`

```json
{"type":"ping","id":7,"t":1796010283000}
```

```json
{"type":"pong","id":7,"t":1796010283000,"serverTs":1796010283163}
```

`t` é livre (ecoado): use o relógio do app para medir RTT. `serverTs` é o relógio do
desktop (ms Unix UTC), útil para estimar a diferença de relógio e a idade de `data.ts`.
`ping` e `pong` são aceitos antes da autenticação.

O servidor envia um `ping` JSON da aplicação a cada 15 s para todos os clientes
conectados. **Não** envia frames de controle RFC 6455 (opcode 0x9): alguns clientes
antigos (Android 4.x / HP 7.1) encerram a ligação ao recebê-los. Se o cliente enviar
um `ping`, o servidor responde `pong` (ecoando `id` e `t` quando presentes, com
`serverTs`).

O cliente **deve** responder ao `ping` do servidor com um `pong` JSON (pode ecoar `id`
e `t`) ou enviar outro tráfego de aplicação (`ping` próprio, `setInterval`, `auth`,
etc.) em menos de 45 s. O timeout de ociosidade de 45 s considera **apenas o tráfego
recebido** do cliente: frames de texto ou binário, close, e pong (JSON ou o pong RFC
6455 opcode 0xA, caso o cliente mesmo envie um ping 0x9). O envio do servidor
(snapshots, `ping` JSON, outros textos) **não** renova esse prazo. Sem nenhum tráfego
de entrada por 45 s, a conexão é derrubada.

### 7.13 `unpair` (cliente → servidor)

```json
{"type":"unpair"}
```

Resposta: `{"type":"unpaired","deviceId":"…"}` e close `1000` (`"unpaired"`). O token
deixa de valer imediatamente. Use no "Esquecer este PC" do app.

### 7.14 `error` (servidor → cliente)

```json
{"type":"error","code":"INVALID_INTERVAL","message":"intervalMs must be one of intervalsMs",
 "fatal":false,"id":1,"intervalsMs":[500,750,1000,1500,2000]}
```

| Campo | Tipo | Descrição |
|---|---|---|
| `code` | string | Código estável ([§8](#8-erros-e-códigos-de-fechamento)). **Decida pelo `code`, nunca pelo `message`.** |
| `message` | string | Texto em inglês para log/depuração (pode mudar). |
| `fatal` | bool | `true` → o servidor fecha a conexão logo em seguida (o close code vem a seguir). |
| `id` | string \| number | Presente quando a requisição tinha `id` (`setInterval`, tipo desconhecido). |
| `intervalsMs` | int[] | Só em `INVALID_INTERVAL`. |

### 7.15 `bye` (servidor → cliente)

```json
{"type":"bye","reason":"shutdown"}
```

`reason`: `"shutdown"` (app desktop encerrando) ou `"disabled"` (usuário desligou o
servidor na tela "Conectar celular"). Segue close `1001`. **Não reconecte em laço
rápido** após `bye`: use backoff ([§12.1](#121-reconexão)).

## 8. Erros e códigos de fechamento

### 8.1 Códigos de `error`

| `code` | Fatal? | Close | Quando | O que o app faz |
|---|---|---|---|---|
| `BAD_MESSAGE` | não* | (4400) | JSON inválido, tipo desconhecido, `method` inválido. *Fatal com `4400` se exceder 20 msgs/s. | Corrigir o cliente; logar. |
| `NOT_AUTHENTICATED` | sim | `4401` / `4408` | Mensagem que exige autenticação antes de `authOk` (`4401`) ou 10 s sem autenticar (`4408`). | Autenticar logo após conectar. |
| `AUTH_FAILED` | sim | `4401` | Token/deviceId inválido, revogado ou expirado. | Apagar credenciais deste PC e pedir novo pareamento. |
| `PAIRING_CLOSED` | não | — | `pair` sem janela de pareamento aberta (ou já usada). | "Abra *Conectar celular* no PC (ou gere novo código) e tente de novo." |
| `PAIRING_FAILED` | não / sim | `4401` se fatal | PIN/código errado. Fatal na 3ª falha da conexão ou ao esgotar 5 tentativas na janela. | Pedir para conferir o PIN; após fatal, gerar novo código no PC. |
| `ALREADY_AUTHENTICATED` | não | — | `pair`/`auth` numa conexão já autenticada. | Ignorar. |
| `TOO_MANY_CLIENTS` | sim | `4429` | Já há 4 dispositivos autenticados. | Avisar; tentar mais tarde. |
| `INVALID_INTERVAL` | não | — | `setInterval` com valor fora da lista. | Usar um valor de `intervalsMs`. |
| `UNSUPPORTED_PROTOCOL` | sim | `4406` | `hello` do cliente com `protocol` ≠ 1. | Avisar para atualizar app/desktop. |
| `DEVICE_REVOKED` | sim | `4403` | Dispositivo removido no desktop durante a sessão. | Apagar credenciais; voltar ao pareamento. |

### 8.2 Códigos de fechamento WebSocket

| Close | Significado | Reconectar? |
|---|---|---|
| `1000` | Normal (`unpaired`, ou o cliente fechou). | Só se o usuário pedir. |
| `1001` | Desktop encerrando/desligando o servidor (`server shutdown`, após `bye`). | Sim, com backoff. |
| `1002` / `1003` / `1007` / `1009` | Erro de protocolo WS / frame binário / UTF-8 inválido / mensagem grande demais. | Corrigir o cliente. |
| `4400` | Mensagem malformada em excesso / rate limit. | Sim, com backoff, após corrigir. |
| `4401` | Falha de autenticação/pareamento. | Não com as mesmas credenciais. |
| `4403` | Dispositivo revogado. | Não; parear de novo. |
| `4406` | Protocolo não suportado. | Não. |
| `4408` | Timeout de autenticação (10 s). | Sim, autenticando logo. |
| `4409` | Substituída por uma conexão mais nova do mesmo `deviceId`. | **Não** (a outra conexão é a válida — evita duas instâncias brigando). |
| `4429` | Limite de dispositivos simultâneos. | Mais tarde. |
| (sem close / erro de rede) | Wi-Fi caiu, PC dormiu, IP mudou. | Sim, com backoff + redescoberta. |

## 9. Intervalo de amostragem

| Item | Valor |
|---|---|
| Permitidos | `500`, `750`, `1000`, `1500`, `2000` ms (sempre leia `intervalsMs` do `hello`/`authOk`; a lista pode crescer). |
| Padrão | `1000` ms (desktop sem clientes pedindo outro valor). |
| Escopo | **Global no desktop**: muda a coleta de hardware **e** a janela de leitura de FPS/frametime; a janela do desktop e o overlay passam a atualizar no mesmo ritmo. |
| Política com vários clientes | **O menor intervalo pedido** entre os dispositivos autenticados vence. Quem não pediu não "vota". Quando o último que pediu sai, volta ao padrão do desktop. |
| Fonte da verdade | O **desktop**. O app deve exibir `intervalAck.effectiveMs`, `intervalChanged.effectiveMs` e `snapshot.intervalMs` — não o valor que pediu. |

Detalhes de tempo (medidos no Xeon E5-2690 v3, build Debug, com um cliente):

| Pedido | Δ médio de `data.ts` | mín–máx | chegada média no cliente |
|---|---|---|---|
| 500 ms | 500 ms | 404–607 | 498 ms |
| 750 ms | 750 ms | 747–753 | 729 ms |
| 1000 ms | 1000 ms | 995–1006 | 1000 ms |
| 1500 ms | 1500 ms | 1455–1544 | 1500 ms |
| 2000 ms | 2000 ms | 1986–2017 | 1995 ms |

- `data.ts` é o instante em que o desktop **concluiu a leitura de hardware** daquela
  amostra; o envio ocorre logo depois (latência na LAN tipicamente < 10 ms).
- A primeira amostra após uma troca de intervalo pode vir até 1 intervalo antigo depois.
- Os valores de **FPS/frametime** são calculados sobre a janela de amostragem e chegam
  com **~1–2 s de atraso** em relação à tela do jogo (PresentMon/ETW agrega eventos em
  lotes). Em 500 ms os números de FPS ficam mais "nervosos"; 1000 ms é o equilíbrio.
- Custo no desktop: o servidor em si é irrelevante (sem cliente não serializa nada; com
  cliente, ~1,9 KB por amostra). O custo vem da coleta, que é proporcional à frequência.

## 10. Schema `MetricsSnapshot` v1

O objeto `data` de toda mensagem `snapshot`. **Todos os campos listados estão sempre
presentes** no schema 1; os marcados "nullable" podem valer `null` quando o sensor não
está disponível. `null` significa **"desconhecido"**, nunca zero (ex.: `fanRpm: 0` é
ventoinha parada no modo zero-RPM; `fanRpm: null` é "não sei").

Formato numérico: números reais saem com até 3 casas decimais e sem zeros à direita
(`13`, `12.5`, `9.865`); valores não finitos viram `null`. **Leia todo número como
`double`**, exceto os inteiros indicados. Inteiros grandes (`totalBytes`) cabem com
folga em 2^53.

### 10.1 Nível superior

| Campo | Tipo | Unidade | Nullable | Descrição |
|---|---|---|---|---|
| `schema` | int | — | não | Versão do schema (`1`). |
| `seq` | uint64 | — | não | Contador de amostras do desktop; +1 por amostra. **Recomeça do zero quando o desktop reinicia** (se `seq` diminuir, limpe gráficos). Pode **pular** valores (cliente lento). |
| `ts` | int64 | ms Unix UTC | não | Instante da amostra (relógio do desktop). Use como eixo X dos gráficos. |
| `hardwareValid` | bool | — | não | `false` até a primeira coleta de hardware terminar; nesse caso `cpu`/`gpu`/`memory` vêm zerados/vazios e devem ser exibidos como "carregando". |
| `cpu` | objeto | | não | [§10.2](#102-cpu) |
| `gpu` | objeto | | não | [§10.3](#103-gpu) |
| `memory` | objeto | | não | [§10.4](#104-memory) |
| `frame` | objeto | | não | [§10.5](#105-frame) |

### 10.2 `cpu`

| Campo | Tipo | Unidade | Nullable | Descrição |
|---|---|---|---|---|
| `name` | string | — | não | Modelo, ex.: `"Intel(R) Xeon(R) CPU E5-2690 v3 @ 2.60GHz"`. |
| `usage` | number | % (0–100) | não | Uso total. |
| `freqMHz` | number | MHz | não | Frequência média atual (todas as threads). |
| `tempC` | number | °C | **sim** | Temperatura principal (pacote/Tctl). `null` se indisponível. |
| `pkgTempC` | number | °C | **sim** | Temperatura do pacote (quando há leitura separada). |
| `powerW` | number | W | **sim** | Potência do pacote (RAPL). |
| `dramPowerW` | number | W | **sim** | Potência da DRAM (RAPL), quando suportado. |
| `cores` | int | — | não | Núcleos físicos. |
| `threads` | int | — | não | Processadores lógicos. |
| `coreTempsC` | number[] | °C | não (pode ser `[]`) | Temperatura por núcleo físico, em ordem. |
| `fans` | `{name: string, rpm: int}`[] | RPM | não (pode ser `[]`) | Ventoinhas da placa-mãe lidas pelo Super I/O. |
| `perThread` | `{id: int, freqMHz: number, usage: number}`[] | MHz, % | não (pode ser `[]`) | Uma entrada por processador lógico; `id` = índice lógico (0…threads-1). |
| `source` | string | — | não (pode ser `""`) | Backend de sensores (texto livre, só para exibir/depurar). |

> No Windows, temperaturas/potência da CPU dependem de um driver de baixo nível
> opcional (PawnIO). Sem ele, `tempC`, `pkgTempC`, `powerW`, `dramPowerW` são `null` e
> `coreTempsC`/`fans` vêm vazios — o app deve esconder esses cartões, não mostrar 0.

### 10.3 `gpu`

| Campo | Tipo | Unidade | Nullable | Descrição |
|---|---|---|---|---|
| `vendor` | string | — | não | `"AMD"`, `"NVIDIA"`, `"Intel"` ou `""` se desconhecido. |
| `model` | string | — | não | Ex.: `"AMD Radeon RX 6750 XT"`. |
| `usage` | number | % | **sim** | Uso do núcleo gráfico. |
| `tempC` | number | °C | **sim** | Temperatura "edge". |
| `hotspotC` | number | °C | **sim** | Temperatura de junção/hotspot. |
| `freqMHz` | number | MHz | **sim** | Clock atual do núcleo. |
| `powerW` | number | W | **sim** | Potência da placa/ASIC (conforme o driver). |
| `fanRpm` | number | RPM | **sim** | Ventoinha da GPU (`0` = parada). |
| `voltageMv` | number | mV | **sim** | Tensão do núcleo. |
| `vramUsedMB` | number | MiB | **sim** | VRAM em uso. |
| `vramTotalMB` | int | MiB | não | VRAM total (`0` se desconhecida). |
| `driver` | string | — | não | Versão do driver (`""` se desconhecida). |

### 10.4 `memory`

| Campo | Tipo | Unidade | Nullable | Descrição |
|---|---|---|---|---|
| `totalBytes` | uint64 | bytes | não | RAM física total. |
| `usedBytes` | uint64 | bytes | não | Em uso. |
| `freeBytes` | uint64 | bytes | não | Disponível. |
| `usage` | number | % | não | `usedBytes / totalBytes × 100`. |

### 10.5 `frame`

Métricas do jogo/aplicativo 3D em primeiro plano.

| Campo | Tipo | Unidade | Nullable | Descrição |
|---|---|---|---|---|
| `active` | bool | — | não | `true` quando a captura está medindo um processo (`pid` ≠ `0`). |
| `pid` | uint | — | não | PID do processo (`0` = nenhum). |
| `process` | string | — | não | Nome do executável/jogo (`""` = nenhum). |
| `api` | string | — | não | API gráfica: `"Direct3D 11"`, `"Direct3D 12"`, `"Vulkan"`, `"OpenGL"`… (`""` = desconhecida). Texto livre. |
| `fps` | number | quadros/s | **sim** | FPS médio na janela de amostragem. |
| `frameTimeMs` | number | ms | **sim** | Frametime médio. |
| `frameTimeP99Ms` | number | ms | **sim** | Percentil 99 do frametime. **1% low FPS = `1000 / frameTimeP99Ms`.** |
| `presentMode` | string | — | não | Windows (PresentMon): ex. `"Composed: Flip"`, `"Hardware: Independent Flip"`. `""` em Linux/desconhecido. Texto livre. |
| `source` | string | — | não | `"PresentMon/ETW"` (Windows), `"LD_PRELOAD hook"` ou `"XCB Present"` (Linux), `""`. |
| `status` | string | — | não | Motivo, **em português, para exibir**, quando não há dados (ex.: `"captura de FPS parada (sem jogo detectado)"`). `""` quando tudo ok. Não interprete por conteúdo. |

**Sem jogo detectado:** `active=false`, `pid=0`, `process=""`, `api=""`, `fps`/`frameTimeMs`/`frameTimeP99Ms` = `null`,
`status` com o motivo (no Windows, com a sessão ETW ativa, `status` fica `""`; texto só quando a captura está
indisponível, ex. sem permissão). O app mostra "Nenhum jogo" e continua exibindo CPU/GPU/RAM normalmente.

**Qual processo é medido (Windows):** só jogos e apps 3D/criação; nunca navegador nem player de vídeo.
A regra, em ordem:

1. **Nunca:** o DWM (compõe a área de trabalho na taxa do monitor, ex. 75 Hz), o shell do Windows
   (explorer, menu Iniciar, pesquisa…) e o próprio Fusion Monitor.
2. **Sempre medir** (lista de permitidos, se o processo está desenhando quadros): por padrão `blender`,
   `unity`, `unrealeditor*`, `ue4editor*`, `ue5editor*`, `resolve`, `adobe premiere pro`, `afterfx`,
   `cinema 4d`, `maya`, `3dsmax`, `houdini*`, Substance 3D Painter/Designer, `godot*`, `zbrush`,
   `toolbag` (Marmoset), `vegas*`, e benchmarks (`superposition`, `heaven`, `valley`, `3dmark*`,
   `furmark*`). **Vence a lista de bloqueados.**
3. **Nunca medir** (lista de bloqueados), nem em tela cheia: navegadores (`chrome`, `msedge`,
   `msedgewebview2`, `firefox`, `opera`, `brave`, `vivaldi`…), CEF/Electron/webviews (`*cefsubprocess`
   como `EACefSubProcess.exe`, `*webhelper` como `steamwebhelper.exe`, `discord`, `spotify`, `code`…),
   `obs64` e players de vídeo (`vlc`, `mpc-hc*`, `mpc-be*`, `mpv`, `potplayer*`, `video.ui`,
   `microsoft.media.player`, `wmplayer`…). Vale também para o jogo detectado.
4. **Tela cheia / flip independente** (`presentMode` `"Hardware: …"`): jogos.
5. **Demais apps:** só se estiverem **em primeiro plano**, desenhando quadros **e** com uso de GPU
   3D/Compute ≥ limiar (padrão **15%**) por ~2 s; deixam de contar após ~3 s abaixo de ~55% do limiar
   (15% → ~8%). O uso vem dos contadores do Windows `\GPU Engine(pid_*_engtype_*)\Utilization Percentage`
   (os do Gerenciador de Tarefas), somando por PID só os motores 3D, Compute e equivalentes
   (`High Priority 3D/Compute`, `Graphics` da NVIDIA). Decodificação/codificação/processamento de
   vídeo e Copy **não** contam, por isso um vídeo 4K não passa do limiar.

O jogo detectado com certeza (jogo instalado reconhecido ou app em tela cheia) tem prioridade quando está
desenhando quadros; parado há alguns segundos, ou detectado só por heurística fraca, vale a regra acima. As listas (nome do executável, sem diferenciar maiúsculas, `.exe` opcional, `*` curinga) e o
limiar ficam em QSettings `fps/allowlist`, `fps/denylist`, `fps/gpuThresholdPercent` e na seção
"4. Medição de FPS" da configuração do overlay. Sem processo elegível: `active=false`, `pid=0`,
`process=""`, `api=""`, FPS `null`. Assim, sem jogo aberto não aparece um FPS "fantasma" igual à taxa do
monitor, nem um FPS de vídeo ou de prévia 3D no navegador.

### 10.6 Exemplo real

Capturado no PC de desenvolvimento (Xeon E5-2690 v3 + RX 6750 XT, sem driver PawnIO;
`perThread` encurtado de 24 para 3 entradas):

```json
{"type":"snapshot","intervalMs":1000,"data":{
  "schema":1,"seq":11,"ts":1796011452316,"hardwareValid":true,
  "cpu":{"name":"Intel(R) Xeon(R) CPU E5-2690 v3 @ 2.60GHz","usage":9.865,"freqMHz":1682.768,
         "tempC":null,"pkgTempC":null,"powerW":null,"dramPowerW":null,"cores":12,"threads":24,
         "coreTempsC":[],"fans":[],
         "perThread":[{"id":0,"freqMHz":1215.099,"usage":15.625},
                      {"id":1,"freqMHz":1207.834,"usage":4.688},
                      {"id":2,"freqMHz":2540.941,"usage":28.125}],
         "source":""},
  "gpu":{"vendor":"AMD","model":"AMD Radeon RX 6750 XT","usage":13,"tempC":42,"hotspotC":45,
         "freqMHz":101,"powerW":14,"fanRpm":0,"voltageMv":843,"vramUsedMB":1695,
         "vramTotalMB":12272,"driver":"32.0.21045.29003"},
  "memory":{"totalBytes":34195185664,"usedBytes":13759090688,"freeBytes":20436094976,"usage":40.237},
  "frame":{"active":false,"pid":0,"process":"","api":"",
           "fps":null,"frameTimeMs":null,"frameTimeP99Ms":null,
           "presentMode":"","source":"PresentMon/ETW","status":""}}}
```

## 11. Versionamento e compatibilidade

Há três números independentes:

| Número | Onde | Muda quando |
|---|---|---|
| `protocol` | `hello`, TXT `proto` | Mudança **incompatível** nas mensagens (remover/renomear campo ou tipo, mudar semântica, mudar autenticação). |
| `schema` | `hello`, `data.schema`, TXT `schema` | Mudança **incompatível** no `MetricsSnapshot` (remover/renomear campo, mudar tipo/unidade, deixar nullable um campo que não era). |
| `v` | QR | Mudança incompatível no payload do QR. |

Regras:

- **Mudanças aditivas não mudam a versão**: novos campos (opcionais), novos tipos de
  mensagem, novos códigos de erro, novos valores de `reason`, novos intervalos em
  `intervalsMs`, novos TXT records. Por isso o app **deve ignorar o que não conhece**.
- O app deve verificar `hello.protocol` e `data.schema`: se forem **maiores** que os
  suportados, mostrar "Atualize o app" (ainda pode tentar exibir o que reconhece); se
  forem **menores**, mostrar "Atualize o NyFusion Monitor no PC".
- O cliente pode declarar `hello.protocol`; versões futuras do desktop poderão usá-lo para
  falar uma versão antiga. Na versão 1, valor diferente de 1 é rejeitado (`4406`).

## 12. Cenários e comportamento esperado

### 12.1 Reconexão

- Em queda sem `bye` (rede/sono) ou após `1001`: backoff exponencial **1 s, 2 s, 4 s,
  8 s, 15 s, 30 s (máx.)**, com ±20 % de jitter. Reinicie o backoff ao conseguir `authOk`.
- Quando o SO avisar que a rede mudou/voltou (Wi-Fi reconectou), tente na hora.
- Ordem de hosts: último que funcionou → `hosts` do QR salvo → mDNS procurando o mesmo
  `serverId` (TXT `id`) → pedir ao usuário.
- A cada reconexão: `auth` com o token → reenviar `setInterval` se o usuário escolheu
  um intervalo diferente do padrão → continuar.
- **Não** reconecte automaticamente após `4401`, `4403`, `4406`, `4409`.
- Dados "velhos": se nenhum `snapshot` chegar em `3 × intervalMs + 2 s`, marque a UI
  como desatualizada e envie `ping`; sem `pong` em 5 s, feche e reconecte.

### 12.2 Troca de intervalo no meio da sessão

Envie `setInterval` a qualquer momento. Snapshots continuam chegando; o próximo já pode
vir no ritmo novo ou ainda no antigo (no máximo um). Atualize a UI com `effectiveMs` do
`intervalAck` e, a partir daí, com `snapshot.intervalMs`.

### 12.3 Vários clientes

Até 4 dispositivos autenticados ao mesmo tempo, todos recebendo os mesmos snapshots. O
menor intervalo pedido vence para todos; os outros recebem `intervalChanged`. Se um app
quer menos dados que o ritmo efetivo, pode **descartar** snapshots localmente (ex.:
exibir 1 a cada 2) — o desktop não envia ritmos diferentes por cliente.

### 12.4 Desktop na bandeja, headless, janela fechada

Não muda nada para o app: o servidor vive no processo, não na janela. Fechar a janela
principal (com bandeja) apenas a esconde.

### 12.5 Nenhum jogo em execução

Snapshots continuam chegando normalmente; só `frame` indica ausência ([§10.5](#105-frame)).

### 12.6 Servidor desligado no desktop

Se o usuário desmarcar "Permitir conexão do app mobile" (ou iniciar com `--no-mobile`),
os clientes recebem `bye` `"disabled"` + `1001`, o anúncio mDNS some e novas conexões são
recusadas no TCP. Mostre "Conexão desativada no PC" depois de algumas tentativas.

### 12.7 PC dormindo / bloqueado / reiniciado

- Sono/hibernação: conexão cai sem `bye` → reconexão com backoff.
- Reinício do app desktop: `bye` `"shutdown"`; ao voltar, `seq` recomeça e a porta pode
  ser outra se 47800 estiver ocupada — o mDNS/QR informam a nova.
- `serverId`, dispositivos e tokens **sobrevivem** a reinícios do desktop.

### 12.8 Dispositivo removido

Durante a sessão: `DEVICE_REVOKED` + `4403`. Numa reconexão: `AUTH_FAILED` + `4401`. Em
ambos, apague as credenciais daquele `serverId` e volte à tela de pareamento.

### 12.9 Mais de um PC

Guarde as credenciais **por `serverId`**. O `hello` sempre traz o `serverId`; se não
for o esperado (outro PC assumiu o IP), não envie o token — procure o PC certo.

### 12.10 App em segundo plano

iOS suspende sockets em background; Android pode matar a conexão. Ao voltar ao primeiro
plano: se a conexão caiu, reconecte; se não, envie `getSnapshot` para atualizar a tela na
hora. Não é necessário manter conexão em background.

## 13. Fluxo completo passo a passo

**Primeira vez (QR):**

1. No PC: abrir NyFusion Monitor → botão **MOBILE** na barra lateral (ou ícone da
   bandeja → **Conectar celular…**). A tela mostra QR, PIN e endereços; o pareamento fica
   aberto por 5 min.
2. No app: "Adicionar PC" → escanear o QR → validar `app=="nyfm"`, `v==1`, `exp` futuro.
3. Conectar em `ws://192.168.0.30:47800/nyfm` (primeiro de `hosts`; em falha, o próximo).
4. Receber:
   ```json
   {"type":"hello","protocol":1,"schema":1,"serverId":"af9cce06-…","pairingOpen":true, …}
   ```
   Conferir `serverId` = `serverId` do QR.
5. Enviar:
   ```json
   {"type":"hello","protocol":1,"client":"NyFusion Mobile","clientVersion":"1.0.0"}
   {"type":"pair","method":"code","code":"qNeSRlyOPTNq7bIUuC5NEw","deviceName":"Pixel 8"}
   ```
6. Receber `authOk` com `newPairing:true` e `token` → **salvar** `{serverId, deviceId,
   token, name, host, port}` no armazenamento seguro.
7. Receber o primeiro `snapshot` (imediato) e depois um por segundo.
8. Usuário escolhe 0,5 s:
   ```json
   {"type":"setInterval","intervalMs":500,"id":"u1"}
   ```
   → `{"type":"intervalAck","id":"u1","requestedMs":500,"effectiveMs":500}` → snapshots a
   cada 500 ms, com `intervalMs:500`.

**Primeira vez (PIN, sem câmera):** descobrir via mDNS (ou digitar IP:porta), conectar,
enviar `{"type":"pair","method":"pin","pin":"248913","deviceName":"iPad"}`.

**Próximas vezes:**

1. Conectar no último host; receber `hello`; conferir `serverId`.
2. `{"type":"auth","method":"token","deviceId":"…","token":"…"}` → `authOk` (`newPairing:false`) → `snapshot`.
3. Reenviar `setInterval` com a preferência do usuário.

**Esquecer o PC:** `{"type":"unpair"}` → `unpaired` → close `1000` → apagar credenciais.

## 14. Notas para a implementação mobile

**Bibliotecas sugeridas**

| Plataforma | WebSocket | mDNS/DNS-SD | QR |
|---|---|---|---|
| Flutter | `web_socket_channel` / `dart:io WebSocket` | `bonsoir` ou `nsd` | `mobile_scanner` |
| Android (Kotlin) | OkHttp `WebSocket` | `NsdManager` (`_nyfusion._tcp`) | ML Kit Barcode / CameraX |
| iOS (Swift) | `URLSessionWebSocketTask` ou `NWConnection` | `NWBrowser` (Bonjour) | AVFoundation / VisionKit |
| React Native | `WebSocket` nativo | `react-native-zeroconf` | `react-native-vision-camera` |

**iOS**

- `Info.plist`: `NSLocalNetworkUsageDescription` (texto explicando o acesso à rede local)
  e `NSBonjourServices` = `["_nyfusion._tcp"]` — sem isso o iOS 14+ bloqueia a descoberta
  e a conexão local.
- ATS: `ws://` para IPs locais exige `NSAppTransportSecurity` → `NSAllowsLocalNetworking = YES`.

**Android**

- Permissões: `INTERNET`, `ACCESS_NETWORK_STATE`, `ACCESS_WIFI_STATE`,
  `CHANGE_WIFI_MULTICAST_STATE` (adquira um `MulticastLock` durante a descoberta se usar
  biblioteca de mDNS própria; o `NsdManager` dispensa).
- Android 9+ bloqueia tráfego em claro por padrão: use `network_security_config.xml`
  com `cleartextTrafficPermitted="true"` (idealmente só para o caso local) — o OkHttp
  respeita essa política também para `ws://`.

**Parsing e UI**

- Parse tolerante: ignore campos desconhecidos; trate `null` como "—"; números como `double`.
- Deduplicar/ordenar por `seq`; eixo X dos gráficos por `data.ts`.
- 1% low = `1000 / frameTimeP99Ms`.
- Esconda cartões cujo valor é sempre `null` (ex.: temperatura da CPU sem driver).
- Nunca registre o token em log. Não mostre o `code` do QR na UI.
- Timeouts: 1,5–3 s para conectar em cada host; 5 s esperando `authOk`.
- Economia de bateria: ofereça 1,5–2 s como padrão em bateria; feche a conexão quando o
  app for para background.

**Cliente mínimo de referência (pseudocódigo)**

```text
ws = connect("ws://" + host + ":" + port + "/nyfm", subprotocol="nyfm.v1")
hello = recv()                      # type == "hello"
assert hello.serverId == saved.serverId
if saved.token: send({type:"auth", deviceId:saved.deviceId, token:saved.token})
else:           send({type:"pair", method:"code", code:qr.code, deviceName:deviceName()})
loop:
  m = recv()
  switch m.type:
    "authOk":          if m.newPairing: secureStore(m.serverId, m.deviceId, m.token)
                       if userInterval: send({type:"setInterval", intervalMs:userInterval, id:"u"})
    "snapshot":        render(m.data); ui.interval = m.intervalMs
    "intervalAck":     ui.interval = m.effectiveMs
    "intervalChanged": ui.interval = m.effectiveMs
    "error":           handle(m.code); if m.fatal: break
    "bye":             break
    default:           ignore
```

## 15. Lado desktop: ligar, parear, firewall

### 15.1 Iniciar

O servidor sobe automaticamente com o app (configuração "Permitir conexão do app
mobile", ligada por padrão), em qualquer modo:

```powershell
ny_fusion_monitor.exe                 # janela normal
ny_fusion_monitor.exe --background    # só bandeja (recomendado para uso com o celular)
ny_fusion_monitor.exe --headless      # sem janela e sem bandeja
ny_fusion_monitor.exe --quit          # encerra a instância em execução
```

Opções do servidor mobile:

| Opção | Efeito |
|---|---|
| `--no-mobile` | Não inicia o servidor nesta sessão (não altera a configuração salva). |
| `--mobile-port N` | Usa exatamente a porta `N` (1024–65535), sem tentar outras. |
| `--mobile-bind ADDR` | Escuta só em `ADDR` (precisa ser local/privado; ex.: `127.0.0.1` para testes — sem prompt de firewall e sem mDNS). |
| `--pair` | Pede à instância em execução para abrir o pareamento e imprime PIN, URLs, QR em texto e o payload. |

### 15.2 Parear

- **Tela "Conectar celular"**: botão **MOBILE** (barra lateral) ou bandeja → **Conectar
  celular…**. Mostra: liga/desliga do servidor, status (porta, dispositivos, intervalo),
  status do mDNS, URLs para conexão manual, **QR**, **PIN**, contagem regressiva,
  "Gerar novo código" e a lista de dispositivos pareados ("Remover"/"Remover todos").
  O pareamento fica aberto enquanto a tela estiver visível (máx. 5 min por código) e
  fecha quando ela é fechada.
- **Terminal** (útil em `--background`/`--headless`):

  ```text
  > ny_fusion_monitor.exe --pair
  Pareamento aberto por 299 s (uso único).
  PIN: 764286
  Endereços:
    ws://192.168.0.30:47800/nyfm
    ws://DRAGON.local:47800/nyfm
  QR (escaneie no app):
  █████████████…
  QR payload: {"app":"nyfm","code":"…","exp":…,"hosts":[…],"port":47800,…,"v":1}
  ```

### 15.3 Onde fica a configuração

`QSettings("Nyfari", "NyFusionMonitor")`, grupo `mobile`:

| Chave | Conteúdo |
|---|---|
| `mobile/enabled` | bool, servidor ligado (padrão `true`). |
| `mobile/serverId` | UUID gerado na primeira execução. |
| `mobile/devices/<deviceId>/name` | Nome do dispositivo. |
| `mobile/devices/<deviceId>/tokenSha256` | SHA-256 (hex) do token. **O token em si não é guardado.** |
| `mobile/devices/<deviceId>/pairedAt`, `lastSeen` | ISO-8601 UTC. |

Windows: `HKCU\Software\Nyfari\NyFusionMonitor\mobile`. Linux: `~/.config/Nyfari/NyFusionMonitor.conf`.

Variáveis de ambiente de desenvolvimento: `NY_MOBILE_SETTINGS_INI=<arquivo.ini>` (usa um
INI em vez do registro — testes), `NY_MOBILE_MDNS_TEST=1` (anuncia no mDNS mesmo com
`--mobile-bind`).

### 15.4 Firewall do Windows

- Na **primeira vez** que o app escuta na rede (porta 47800, todas as interfaces), o
  Windows mostra "O Firewall do Windows bloqueou alguns recursos deste aplicativo".
  Marque **apenas "Redes privadas"** e clique em Permitir. O NyFusion Monitor **não
  cria nem altera regras sozinho**.
- A rede Wi-Fi/Ethernet de casa precisa estar com perfil **Privado** (Configurações →
  Rede e Internet → propriedades da rede). Em perfil Público o celular não conecta — é
  melhor mudar o perfil do que liberar o app em redes públicas.
- Alternativa manual (**Prompt de Comando como administrador**), restrita a redes
  privadas e às portas do app:

  ```bat
  netsh advfirewall firewall add rule name="NyFusion Monitor (LAN)" dir=in action=allow ^
        program="C:\caminho\para\ny_fusion_monitor.exe" protocol=TCP localport=47800-47809 ^
        profile=private remoteip=localsubnet
  rem remover:
  netsh advfirewall firewall delete rule name="NyFusion Monitor (LAN)"
  ```

- O mDNS (UDP 5353) é respondido pelo próprio serviço DNS do Windows, coberto pela regra
  nativa "mDNS (UDP-In)" do perfil privado; o app não abre socket multicast.
- Linux (ufw): `sudo ufw allow from 192.168.0.0/16 to any port 47800:47809 proto tcp`.

## 16. Plataformas: o que é Windows-only e o que é compartilhado

| Componente | Windows | Linux | macOS |
|---|---|---|---|
| Servidor WebSocket + protocolo (`WebSocketServer`, `MobileServer`) | ✅ | ✅ (Qt Network puro, mesmo código) | ✅ (mesmo código) |
| Pareamento, tokens, QR (`PairingManager`, `PairingQr`, qrcodegen) | ✅ | ✅ | ✅ |
| Intervalo configurável (`MonitorRuntime::setSampleIntervalMs`) | ✅ | ✅ | ✅ |
| Anúncio mDNS (`ServiceAdvertiser`) | ✅ `DnsServiceRegister` (dnsapi, Windows 10 1809+) | ❌ stub — planejado via Avahi (D-Bus) | ✅ `DNSServiceRegister` (`dns_sd.h` / Bonjour) |
| Fonte de FPS/frametime (`frame.source`) | PresentMon/ETW | LD_PRELOAD hook / XCB Present | ScreenCaptureKit (janela em primeiro plano; requer Gravação da Tela; limitado ao refresh do compositor) |
| Sensores CPU (temp/potência) | PawnIO opcional | hwmon + RAPL | SMC userspace (VirtualSMC/SMCProcessor, struct 80 bytes): temp, consumo, fãs; frequência efetiva estimada por laço de instruções |
| Sensores GPU | ADL / Performance counters | DRM/sysfs | ✅ IOAccelerator `PerformanceStatistics` (AMD neste hardware) |

Sem mDNS no Linux, o app usa QR ou IP manual; o protocolo é idêntico.

## 17. Limitações conhecidas

1. **Sem TLS**: `ws://` em claro. Quem estiver na mesma LAN pode ler os snapshots e
   capturar o token de um dispositivo (e se passar por ele). Mitigação atual: só LAN,
   pareamento com janela curta/uso único, revogação fácil. Futuro: `wss://` com
   certificado autoassinado fixado (fingerprint no QR) — exigiria `protocol` 2.
2. **Intervalo global**: o menor pedido entre os clientes vale para todos e para a janela
   do desktop.
3. **FPS com 1–2 s de atraso** e agregado na janela de amostragem (PresentMon/ETW).
4. **mDNS só no Windows** por enquanto; e o Windows pode resolver `<pc>.local` para IPs
   de adaptadores virtuais (use o TXT `hosts`).
5. Primeira escuta na LAN dispara o **prompt do Firewall do Windows** (decisão do usuário).
6. Máximo de **4 dispositivos** simultâneos; snapshots são descartados para clientes que
   não leem (sem fila infinita).
7. Sem histórico: o desktop envia só o estado atual; gráficos são montados no app.
8. Sem controle remoto: o app só lê métricas e escolhe o intervalo.

## 18. Como o protocolo foi verificado

Testado no Windows (PC "DRAGON") com o app em `--background --mobile-bind 127.0.0.1`
(sem prompt de firewall), configuração num INI temporário (`NY_MOBILE_SETTINGS_INI`) e um
cliente `System.Net.WebSockets.ClientWebSocket` em PowerShell:

- `hello` imediato; comando sem autenticar → `NOT_AUTHENTICATED` + `4401`; silêncio → `4408` em 10 s.
- Token inválido → `AUTH_FAILED` + `4401`; `pair` com janela fechada → `PAIRING_CLOSED`.
- HTTP sem upgrade → `426`; caminho errado → handshake recusado.
- `--pair` → PIN/QR; PIN errado (não fatal), PIN certo → `authOk` + token + snapshot imediato.
- Código do QR reutilizado → `PAIRING_CLOSED` (uso único); 3 erros/conexão e 5/janela → bloqueio.
- Cadência real para 500/750/1000/1500/2000 ms (tabela da [§9](#9-intervalo-de-amostragem)); `600`, `1000.5`, `"1000"` → `INVALID_INTERVAL`.
- Reautenticação por token; mesma conta reconectando → antiga fechada com `4409`.
- Dois dispositivos: 2000 + 500 → efetivo 500 com `intervalChanged`; saída do de 500 → volta a 2000.
- `unpair` → `unpaired` + `1000`; token reutilizado → `AUTH_FAILED`. INI guarda só o SHA-256.
- 21 mensagens em < 1 s → 20 respostas e `BAD_MESSAGE` + `4400`.
- `--quit` com cliente conectado → `bye` + `1001`; sem sessão ETW órfã.
- mDNS: `DnsServiceBrowse`/`DnsServiceResolve` encontram `NyFusion Monitor (DRAGON)._nyfusion._tcp.local`, porta e TXT.
- QR exibido na tela decodificado com `zbarimg` → payload idêntico ao esperado.

## 19. Changelog

| Versão | Data | Mudanças |
|---|---|---|
| protocol **1** / schema **1** / QR `v` **1** | 01/12/2026 | Keepalive: `ping` JSON a cada 15 s, sem ping RFC 0x9 do servidor. Timeout de ociosidade de 45 s baseado só no tráfego recebido do cliente (`pong` ao ping do servidor, ou outro tráfego). `pong` do cliente é aceito antes da autenticação. |
| protocol **1** / schema **1** / QR `v` **1** | 01/12/2026 | macOS: anúncio mDNS via `DNSServiceRegister` (`dns_sd.h`). FPS no macOS continua indisponível sem injeção (snapshot `frame.active=false`, `fps` nulo). |
| protocol **1** / schema **1** / QR `v` **1** | 30/11/2026 | Versão inicial: WebSocket `/nyfm`, descoberta `_nyfusion._tcp`, pareamento por PIN/código do QR, token de dispositivo (SHA-256 no desktop, 90 dias sem uso), mensagens `hello`/`pair`/`auth`/`authOk`/`snapshot`/`setInterval`/`intervalAck`/`intervalChanged`/`getSnapshot`/`ping`/`pong`/`unpair`/`unpaired`/`error`/`bye`, intervalos 500/750/1000/1500/2000 ms. App desktop 0.2.0. |
