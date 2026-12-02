# claude-hud

Um visor de mesa que mostra o que o Claude Code está fazendo. Um bonequinho
laranja dorme, pensa, corre, pede atenção e comemora conforme o estado das
sessões abertas.

![Quadros de cada estado](docs/preview.png)

De cima para baixo: dormindo, parado, pensando, trabalhando, esperando você e
terminou. O ícone à direita diz de onde vem a sessão (PC, nuvem ou celular) e o
número, quantas sessões estão abertas.

Em uma tela maior, o boneco divide o espaço com o que a sessão está fazendo:

![Telas do painel](docs/preview-wide.png)

## Hardware

O firmware roda em duas placas. `ENV` escolhe qual delas o `make` compila e
grava.

### Visor: ESP32-C3 com ST7735 de 96x54 (`ENV=esp32c3`, o padrão)

Mostra só o boneco da sessão mais urgente.

- ESP32-C3 com USB nativo (USB-Serial/JTAG)
- Visor ST7735 de 96x54, SPI de 4 fios, sem CS nem RST ligados

| Sinal | GPIO |
| ----- | ---- |
| SCL   | 6    |
| SDA   | 5    |
| D/C   | 7    |

Pinos e calibração do recorte visível ficam em `src/small/config.h`.

Sem CS, o visor não tem como retomar o alinhamento dos bytes. Se a imagem
congelar, desligue a placa da energia por alguns segundos e ligue de novo.

### Painel: Waveshare ESP32-C6-LCD-1.47 (`ENV=esp32c6`)

Tela ST7789 de 320x172, LED colorido e botão BOOT, tudo já na placa. Pinos,
brilho e orientação ficam em `src/wide/config.h`.

A tela de sempre é o painel geral. À esquerda fica o boneco da sessão em
destaque, com o que ela faz e quanto já gastou de contexto e de dinheiro. À
direita ficam todas as sessões abertas, até 8, cada uma com o projeto (a pasta
de trabalho), há quanto tempo está no estado atual, os subagentes rodando e
uma barra fina com o contexto em uso. As que esperam por você sobem para o
topo e ficam em amarelo. Sobrando espaço, aparece o quanto do limite de uso de
5 horas já foi.

O boneco encena o que a sessão em destaque faz:

| A sessão                                  | O boneco                              |
| ----------------------------------------- | ------------------------------------- |
| edita ou escreve um arquivo               | digita em um notebook                 |
| espera um comando terminar                | confere papéis ao lado de um terminal |
| lê ou busca                               | passa uma lupa em um documento        |
| pesquisa ou lê na internet                | olha um globo girando                 |
| chama subagentes                          | comanda bonequinhos                   |
| usa outra ferramenta                      | gira engrenagens                      |
| trabalha na nuvem                         | mexe em um rack de servidores         |
| trabalha no celular                       | conversa pelo celular                 |
| pensa                                     | tem um balão de pensamento            |
| espera por você                           | pula, acena e mostra uma exclamação   |
| terminou                                  | comemora                              |
| está parada                               | toma um café                          |
| está parada há mais de 5 minutos          | dorme                                 |

A página de detalhe mostra a sessão em destaque por inteiro: o texto completo
do que ela faz ou pergunta e todas as medidas.

| Botão BOOT  | Efeito                                                        |
| ----------- | ------------------------------------------------------------- |
| Toque       | Destaca a sessão seguinte; depois da última, volta à mais urgente |
| Toque longo | Troca entre o painel geral e o detalhe                        |
| 3 segundos  | Vira a tela de cabeça para baixo; a placa lembra da escolha   |

Sem toques por 30 segundos, o destaque volta sozinho para a sessão mais
urgente.

O LED diz o estado da sessão mais urgente sem que você olhe para a tela:

| LED               | Estado         |
| ----------------- | -------------- |
| Vermelho piscando | Esperando você |
| Laranja           | Trabalhando    |
| Azul, respirando  | Pensando       |
| Verde             | Terminou       |
| Apagado           | Parado         |

Se as cores saírem trocadas, a placa tem um LED de outra ordem: mude
`LED_ORDER` em `src/wide/config.h`.

Com tudo parado há 5 minutos, a tela escurece.

## Como funciona

```
hooks do Claude Code ──POST /events──▶ recadeiro ──GET /stream──▶ placa (Wi-Fi)
   (PC, VPS, ...)                    (relay/server.py)
```

O Claude Code dispara hooks a cada mudança de estado. Cada hook chama
`host/claude-hud-hook`, que manda um evento ao recadeiro. A placa mantém uma
conexão aberta com o recadeiro e recebe os eventos conforme chegam. Assim a
placa só precisa de energia e Wi-Fi, e qualquer máquina com acesso à internet
pode aparecer no visor.

Um evento é uma linha:

```
<origem> <estado> [id] [chave=valor ...] [| texto]
```

- `origem`: `pc`, `cloud` ou `phone`
- `estado`: `start`, `idle`, `thinking`, `working`, `waiting`, `done`, `end`
  ou `info`, que só atualiza os detalhes de uma sessão aberta
- `id`: identificador da sessão, até 11 caracteres
- `texto`: o que a sessão faz ou pergunta. Sem a barra, o texto anterior fica;
  com a barra e nada depois, ele é apagado

| Chave | Valor                                             |
| ----- | ------------------------------------------------- |
| `p`   | projeto: o nome da pasta de trabalho              |
| `c`   | % da janela de contexto em uso                    |
| `u`   | custo acumulado, em centavos de dólar             |
| `a`   | subagentes rodando; `a=+1` e `a=-1` somam e tiram |
| `l`   | % do limite de uso de 5 horas                     |
| `k`   | tipo de trabalho, que escolhe a cena do boneco: `code`, `read`, `run`, `web`, `agent` ou `other` |

O visor pequeno só usa a origem, o estado e o id; o resto é para o painel.

A placa guarda até 8 sessões e põe em destaque a mais urgente: esperando você,
depois trabalhando, pensando, terminou e parado. Uma sessão sem eventos há 30
minutos é descartada. Sem conexão com o recadeiro, aparecem barrinhas de sinal
riscadas no canto.

| Hook do Claude Code              | Estado     |
| -------------------------------- | ---------- |
| `SessionStart`                   | `start`    |
| `UserPromptSubmit`               | `thinking` |
| `PreToolUse`                     | `working`  |
| `PreToolUse` de pergunta ao usuário | `waiting` |
| `PostToolUse`                    | `thinking` |
| `Notification` de permissão      | `waiting`  |
| `Stop`                           | `done`     |
| `SessionEnd`                     | `end`      |
| `SubagentStart`, `SubagentStop`  | `info`, com `a=+1` ou `a=-1` |

Contexto, custo e limite de uso não chegam aos hooks: o Claude Code só os
entrega à linha de status. Por isso `host/claude-hud-statusline` entra no
lugar dela, manda as medidas como `info` e chama a linha de status que você já
usava.

O texto de cada evento sai do que o hook recebe: a descrição ou o comando do
Bash, o nome do arquivo lido ou editado, o começo do seu pedido e o começo da
resposta final. Tudo isso passa pelo recadeiro e aparece na tela. Para mandar
só os estados, defina `CLAUDE_HUD_DETAIL=0`.

## Instalação

### 1. Recadeiro

Um servidor HTTP pequeno, sem dependências, em `relay/`. O `docker-compose.yml`
supõe um Traefik que publica serviços por labels e emite certificados Let's
Encrypt. A placa só confia nas raízes da Let's Encrypt (`src/roots.h`).

```sh
cd relay
cp .env.example .env    # RELAY_HOST e RELAY_TOKEN (openssl rand -hex 32)
docker compose up -d --build
```

### 2. Placa

Requer [PlatformIO](https://platformio.org/). Grave o firmware e depois a
configuração de rede, com a placa ligada por USB:

```sh
make flash              # visor ESP32-C3
make flash ENV=esp32c6  # painel ESP32-C6
host/claude-hud-setup
```

As duas placas usam versões diferentes do núcleo Arduino, e o PlatformIO guarda
uma só. Ao trocar de `ENV`, ele baixa a outra de novo, e a primeira compilação
do painel pode falhar no meio da troca: repita o comando.

O `claude-hud-setup` pergunta o nome e a senha do Wi-Fi (só 2,4 GHz) e lê o
endereço e o segredo do recadeiro de `~/.config/claude-hud/env`. Tudo fica
gravado na placa; depois disso ela pode ir para qualquer fonte USB.

No Linux, o usuário precisa de acesso à porta serial. Uma regra de udev resolve
para qualquer placa Espressif:

```sh
echo 'SUBSYSTEM=="tty", ATTRS{idVendor}=="303a", MODE="0666"' | sudo tee /etc/udev/rules.d/99-esp32.rules
sudo udevadm control --reload && sudo udevadm trigger --subsystem-match=tty
```

### 3. Cada máquina com Claude Code

Crie `~/.config/claude-hud/env`, com permissão 600:

```sh
CLAUDE_HUD_SOURCE=pc    # ou cloud, em um servidor
CLAUDE_HUD_URL=https://hud.example.com
CLAUDE_HUD_TOKEN=<o RELAY_TOKEN>
```

Copie os hooks e a linha de status de `host/hooks.example.json` para
`~/.claude/settings.json`, trocando o caminho pelo deste repositório. Se você
já tem uma linha de status, ponha o comando dela depois de
`claude-hud-statusline`. Os scripts dependem de `jq` e `curl`.

Para testar sem o Claude Code:

```sh
echo '{"session_id":"teste"}' | host/claude-hud-hook working
echo '{"session_id":"teste"}' | host/claude-hud-hook end
```

Sem `CLAUDE_HUD_URL`, o hook escreve direto na serial USB da placa, o que
dispensa recadeiro e Wi-Fi quando placa e Claude Code estão na mesma máquina.

Com `CLAUDE_HUD_URL` e `CLAUDE_HUD_DEVICE`, o evento vai pelos dois caminhos.
A placa usa a serial enquanto não alcança o recadeiro e, depois de conectada,
só o que vem dele. Com `CLAUDE_HUD_DEVICE` definida, tire a placa da USB ou
comente a linha antes de gravar um firmware: o hook escreve na mesma porta que
o gravador usa.

## Serial

Com a placa no USB, a serial aceita os mesmos eventos e mais:

| Comando              | Efeito                                         |
| -------------------- | ---------------------------------------------- |
| `ping`               | responde `pong claude-hud`                     |
| `demo`               | liga/desliga um passeio por todos os estados   |
| `shot`               | devolve o quadro atual em hexadecimal          |
| `set <item> <valor>` | grava `ssid`, `pass`, `host` ou `token`        |
| `apply`              | reconecta com o que foi gravado                |
| `status`             | estado da rede, sem revelar senha nem segredo  |
| `click`, `hold`, `flip` | no painel, o mesmo que um toque curto, longo ou de 3 segundos no botão |

`tools/shot.py tela.png` pede um `shot` à placa e grava a imagem.

## Desenvolvimento

O desenho (`src/small/render.cpp` e `src/wide/render.cpp`) e o controle das
sessões (`src/tracker.cpp`) não dependem de Arduino e compilam no PC.

```sh
make test      # testes do controle de sessões e do recadeiro
make preview   # gera out/preview.png e out/preview-wide.png
make firmware  # compila o firmware (ENV=esp32c6 para o painel)
make font      # refaz as letras do painel (src/wide/font.h)
```
