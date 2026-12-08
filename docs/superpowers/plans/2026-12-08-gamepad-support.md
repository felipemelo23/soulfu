# Gamepad Support Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Jogar SoulFu inteiro num controle moderno: andar, lutar, câmera no stick direito, atalhos de painel e navegação por foco em todos os menus (cursor virtual como reserva).

**Architecture:** Etapa 1 troca `SDL_Joystick` por `SDL_GameController` e preenche os mesmos arrays `joystick_*` com 16 índices virtuais fixos, então o motor e o `CONFIG.DAT` não mudam. Etapa 2 adiciona um registro de widgets por quadro nos opcodes de interface de `runsrc.c`, uma escolha de vizinho por direção e cliques sintéticos via `mouse_*`. A lógica pura (zonas mortas, escolha de vizinho, repetição) fica num header sem SDL, testável com `cc`.

**Tech Stack:** C (uma única unidade de tradução, `source/soulfu.c`), SDL2 `SDL_GameController`, OpenGL 1.x, scripts `.SRC` compilados por `ssc`.

**Spec:** [docs/superpowers/specs/2026-12-08-gamepad-support-design.md](../specs/2026-12-08-gamepad-support-design.md)

## Global Constraints

- Compilar só com `make` (nunca arquivos `.c` soltos); novos `.c` entram por `#include` em `source/soulfu.c`.
- 64 bits: nenhum ponteiro em campo de 4 bytes; usar `ptr_to_u32` / `u32_to_ptr` de `arena.c`.
- `float` negativo → `unsigned` satura em arm64: passar por `int` antes.
- Mouse sintético no espaço do jogo (`virtual_x/virtual_y`), sem passar por `display_window_to_game_*`.
- `MAX_JOYSTICK` = 8, `MAX_JOYSTICK_BUTTON` = 16: os 16 índices virtuais usam todos.
- `CONFIG.DAT` e os controles de teclado, mouse e joystick antigo não mudam.
- Mapeamento do gamepad é fixo (sem remapeamento). Gatilhos viram botões digitais (limiar 16384 de 32767).
- Passos de commit só rodam se o usuário pediu commits; senão, pular.

## Review Focus

1. Controle desconectado no meio da partida: o jogador não pode ficar andando sozinho nem travar; o estado dos botões é zerado.
2. Controle conectado depois de o jogo abrir (hot-plug): passa a funcionar sem reiniciar.
3. Foco aponta para um widget que sumiu (janela fechou): o foco cai para outro widget ou fica vazio, sem crash.
4. Mouse real mexido durante a navegação por foco: o destaque some e o mouse tem prioridade, sem clique fantasma.
5. Stick esquerdo ligeiramente fora do centro (drift) em menus: não pode repetir direção sozinho (zona morta).

---

## File Structure

- Create `source/gamepad_logic.h` — funções puras (`static inline`), sem SDL: normalização de eixo, gatilho, escolha de vizinho, repetição.
- Create `tests/test_gamepad_logic.c` — testes das funções acima.
- Create `source/gamepad.c` — abertura/eventos do `SDL_GameController`, estado de UI (registro de widgets, foco, clique sintético, cursor virtual, destaque).
- Modify `source/soulfu.c` (include de `gamepad.c`), `source/soulfu.h` (declarações), `source/input.c` (eventos, mapeamento fixo, câmera), `source/runsrc.c` (hooks de widget e `SystemGet`), `datadir/DEFINE.TXT`, `datadir/WSTATUS.SRC`, `Makefile` (alvo `test`).

---

### Task 1: Lógica pura e alvo `make test`

**Files:**
- Create: `source/gamepad_logic.h`, `tests/test_gamepad_logic.c`
- Modify: `Makefile` (alvo `test`)

**Interfaces:**
- Produces (em `gamepad_logic.h`):
  - Índices virtuais: `GP_BTN_A=0, GP_BTN_B=1, GP_BTN_X=2, GP_BTN_Y=3, GP_BTN_LB=4, GP_BTN_RB=5, GP_BTN_BACK=6, GP_BTN_START=7, GP_BTN_L3=8, GP_BTN_R3=9, GP_BTN_DUP=10, GP_BTN_DDOWN=11, GP_BTN_DLEFT=12, GP_BTN_DRIGHT=13, GP_BTN_LT=14, GP_BTN_RT=15`.
  - `float gp_axis_norm(int raw, int deadzone)` → -1..1; 0 dentro da zona morta; rampa linear fora dela.
  - `int gp_trigger_down(int raw)` → 1 se `raw >= 16384`.
  - `typedef struct { float x0, y0, x1, y1; } GpRect;` e `enum { GP_UP, GP_DOWN, GP_LEFT, GP_RIGHT };`
  - `int gp_focus_pick(const GpRect* rects, int count, int current, int dir)` → índice do vizinho escolhido; `current` se não houver vizinho; `0` se `current` for inválido e `count > 0`; `-1` se `count == 0`.
  - `int gp_repeat_fire(int held, int* timer)` → 1 no primeiro quadro `held`, de novo após 15 quadros e depois a cada 4; zera `*timer` quando `!held`.

- [ ] **Step 1: Escrever os testes que falham** em `tests/test_gamepad_logic.c` (`assert`, `main` retorna 0):
  - `axis_norm`: `gp_axis_norm(4000, 5000) == 0`, `gp_axis_norm(-5000, 5000) == 0`, `gp_axis_norm(32767, 5000) > 0.99f`, `gp_axis_norm(-32768, 5000) <= -1.0f`.
  - `trigger`: `gp_trigger_down(16383) == 0`, `gp_trigger_down(16384) == 1`.
  - `focus_pick`: grade 2x2 de retângulos 10x10 em (0,0), (20,0), (0,20), (20,20): de 0 → `GP_RIGHT` dá 1, `GP_DOWN` dá 2, `GP_UP` e `GP_LEFT` dão 0. Três retângulos em coluna (0,0), (0,20), (30,40) largos: de 0 → `GP_DOWN` dá 1. Alinhado vence deslocado: partindo do retângulo 0 em (0,0), com candidatos A em (0,20) e B em (9,20) (ambos 10x10), `GP_DOWN` escolhe A. `count == 0` → -1; `current = 99` com `count = 2` → 0.
  - `repeat_fire`: sequência de 40 quadros com `held=1` dispara nos quadros 0, 15, 19, 23, ...; um quadro com `held=0` reinicia.

- [ ] **Step 2: Rodar e ver falhar:** `cc -Isource -o /tmp/tgp tests/test_gamepad_logic.c` → erro de compilação (header inexistente).

- [ ] **Step 3: Implementar o header.** `gp_focus_pick`: para cada candidato ≠ `current`, calcular o delta entre centros; descartar se o delta no eixo da direção não for positivo; pontuação = `|delta_eixo| + 2*|delta_lateral|`; menor vence.

- [ ] **Step 4: Alvo no Makefile:** `test:` compila `tests/test_gamepad_logic.c` com `cc -Isource -Wall -o tests/test_gamepad_logic` e executa. Rodar `make test` → saída `OK` (o teste imprime `OK` ao fim) e código 0.

- [ ] **Step 5: Commit** — `git add source/gamepad_logic.h tests Makefile && git commit -m "feat: pure gamepad logic with tests"`

---

### Task 2: Abrir `SDL_GameController` e preencher os arrays virtuais

**Files:**
- Create: `source/gamepad.c`
- Modify: `source/soulfu.c` (incluir `gamepad.c` logo após `input.c`), `source/soulfu.h`, `source/input.c` (substituir abertura em `input_setup` ~359-385 e eventos em `input_read` ~558-595)

**Interfaces:**
- Consumes: Task 1 (`GP_BTN_*`, `gp_axis_norm`, `gp_trigger_down`).
- Produces (em `soulfu.h`, extern): `unsigned char joystick_is_gamepad[MAX_JOYSTICK]`; `float joystick_camera_xy[MAX_JOYSTICK][2]` (stick direito); `unsigned char joystick_trigger_down[MAX_JOYSTICK][2]` (LT, RT, só informativo).
  Em `gamepad.c`: `void gamepad_open(int device_index)`, `void gamepad_close(int joystick_slot)`, `void gamepad_handle_event(SDL_Event* e)` (devolve se tratou), `void gamepad_release_all(int joystick_slot)` (zera botões e eixos).

- [ ] **Step 1:** Em `input_setup`, para cada dispositivo `SDL_IsGameController(i)` → `SDL_GameControllerOpen`, `joystick_is_gamepad[slot] = TRUE`, e `log_message("INFO:     %d...  %s (gamepad)", ...)` com `SDL_GameControllerName`; senão manter o caminho `SDL_Joystick`. O `slot` é o índice na lista.
- [ ] **Step 2:** Em `input_read`, tratar `SDL_CONTROLLERBUTTONDOWN/UP` (traduzir `SDL_CONTROLLER_BUTTON_*` para `GP_BTN_*` e escrever em `joystick_button_pressed/unpressed/down`), `SDL_CONTROLLERAXISMOTION` (stick esquerdo → `joystick_position_xy`, com `JOY_TOLERANCE`; stick direito → `joystick_camera_xy`; gatilhos → `GP_BTN_LT/RT` com `gp_trigger_down`, gerando pressed/unpressed só na mudança), `SDL_CONTROLLERDEVICEADDED` (abrir) e `SDL_CONTROLLERDEVICEREMOVED` (fechar + `gamepad_release_all`). Ignorar eventos `SDL_JOY*` de dispositivos com `joystick_is_gamepad`.
- [ ] **Step 3:** `make` compila sem erro novo. Rodar `./soulfu` sem controle: `LOGFILE.TXT` mostra `Turning on 0 joysticks`. Com controle: linha `(gamepad)` com o nome. Anotar "não validado sem hardware" se não houver controle.
- [ ] **Step 4:** Adicionar `log_message("INFO:   gamepad %d button %d %s", ...)` por botão apenas quando `DEVTOOL` definido, para o usuário conferir o mapeamento.
- [ ] **Step 5: Commit** — `feat: SDL_GameController input layer`

---

### Task 3: Mapeamento fixo de ações

**Files:**
- Modify: `source/input.c` (`input_update` ~162-310)

**Interfaces:**
- Consumes: Task 2 (`joystick_is_gamepad`, `GP_BTN_*`).
- Produces: `static const unsigned char gp_action_button[5] = { GP_BTN_A, GP_BTN_B, GP_BTN_X, GP_BTN_Y, GP_BTN_LB };` (ordem de `PLAYER_DEVICE_BUTTON_LEFT, RIGHT, SPECIAL1, SPECIAL2, ITEMS`).

- [ ] **Step 1:** Em `input_update`, no ramo de joystick (linhas ~222-247), quando `joystick_is_gamepad[joystick]`, usar `gp_action_button[j]` em vez de `player_device_button[i][j]` para `j` 0..4 e para `player_device_inventory_toggle/down` (botão Items).
- [ ] **Step 2:** `make`; teste manual: A ataca, B usa o botão direito, X e Y as habilidades, LB abre o inventário, stick esquerdo anda.
- [ ] **Step 3: Commit** — `feat: fixed gamepad action mapping`

---

### Task 4: Câmera no stick direito e zoom por gatilhos

**Files:**
- Modify: `source/input.c` (`input_camera_controls` ~856-1030)

**Interfaces:**
- Consumes: `joystick_camera_xy`, `joystick_is_gamepad`, `joystick_trigger_down`.

- [ ] **Step 1:** No laço de jogadores joystick (~973), se `joystick_is_gamepad`: somar a `camera_rotation_add_xy[X]` o valor `-joystick_camera_xy[j][X] * 3 * CAMERA_ROTATION_RATE * main_frame_skip` e a `camera_rotation_add_xy[Y]` o valor `joystick_camera_xy[j][Y] * 3 * CAMERA_ROTATION_RATE * main_frame_skip` (cast por `(signed int)`; sinal do Y igual ao do mouse na linha ~919: mexer o stick para cima inclina a câmera como mover o mouse para cima). LT aproxima (`camera_to_distance -= CAMERA_ZOOM_RATE*main_frame_skip`, com os mesmos limites), RT afasta. Pular o bloco de botões MOVE_* para gamepads.
- [ ] **Step 2:** Manual: stick direito gira e inclina; limites `MIN_CAMERA_Y/MAX_CAMERA_Y` respeitados (já aplicados em `display.c:2691`).
- [ ] **Step 3: Commit** — `feat: right-stick camera and trigger zoom`

---

### Task 5: Atalhos de painel (D-pad) e Start = pausa

**Files:**
- Modify: `datadir/DEFINE.TXT` (novas constantes `PLAYER_DEVICE_BUTTON_PANEL_LEFT 10`, `_RIGHT 11`, `_UP 12`, `_DOWN 13`), `source/runsrc.c` (~4335-4350, `SYS_LOCALPLAYERINPUT`), `source/input.c`, `datadir/WSTATUS.SRC` (~1429-1525)

**Interfaces:**
- Produces: `SystemGet(SYS_LOCALPLAYERINPUT, player, PLAYER_DEVICE_BUTTON_PANEL_*)` devolve 1 no quadro em que o botão do D-pad foi apertado (só para gamepad), 0 caso contrário. Valida `k` até 13 onde hoje há checagem contra `MAX_PLAYER_DEVICE_BUTTON`.

- [ ] **Step 1:** Em `runsrc.c`, no `case SYS_LOCALPLAYERINPUT` acrescentar as quatro leituras a partir de `joystick_button_pressed[joystick][GP_BTN_D*]`; fora de gamepad devolver 0.
- [ ] **Step 2:** Em `WSTATUS.SRC`, ao lado do bloco "Stuff for joy-access of non-inventory menu things", tratar: ← abre `gem0`, → abre `gem1`, ↑ abre `gem2`, ↓ fecha todos; copiar o mesmo efeito do combo existente (`garbage_timer = 255`, `joy_mode = TRUE`, `JustifyVertical(self, TRUE)`, `SystemSet(SYS_LOCALPLAYERINPUT, player, 0, FALSE)`); LB ou B (`PLAYER_DEVICE_BUTTON_RIGHT`) com painel aberto fecha, como o código atual de saída de `joy_mode`. Respeitar a regra de `binding.statpts` do código existente.
- [ ] **Step 3:** Em `input_update`, quando `GP_BTN_START` for apertado em gamepad, ligar `key_pressed[SDL_SCANCODE_ESCAPE]` (scancode 41, o que `WFADER.SRC` lê com `KEYESCAPE`) por um quadro.
- [ ] **Step 4:** `make` (recompila `.RUN` com `ssc`); manual: D-pad abre cada painel, LB inventário, Start abre o menu de escape.
- [ ] **Step 5: Commit** — `feat: gamepad panel shortcuts and Start`

---

### Task 6: Registro de widgets e escolha de foco (sem clique ainda)

**Files:**
- Modify: `source/gamepad.c`, `source/soulfu.h`, `source/runsrc.c` (opcodes `WINDOWSTRING` ~5942, `WINDOWIMAGE` ~6217), loop principal em `source/soulfu.c`

**Interfaces:**
- Consumes: Task 1 (`GpRect`, `gp_focus_pick`, `gp_repeat_fire`).
- Produces: `#define GP_KIND_BUTTON 0, GP_KIND_LIST 1, GP_KIND_SLIDER 2, GP_KIND_INPUT 3`;
  `void gp_ui_register(int kind, float x0, float y0, float x1, float y1, unsigned char* object, unsigned short item)` (até 256 por quadro; excedente descartado);
  `void gp_ui_frame_begin(void)` (troca o registro do quadro anterior pelo atual, limpa o novo) e `void gp_ui_update(void)` (lê D-pad/stick esquerdo, move o foco);
  `unsigned char gp_ui_active` e `int gp_ui_focus` (índice no registro do quadro anterior); `void gp_ui_draw_focus(void)` (moldura).

- [ ] **Step 1:** Implementar o registro com duas tabelas (anterior/atual). O foco é guardado por (`object`, `item`), não por índice, e `gp_ui_update` o resolve de novo na tabela anterior; se não achar, escolhe o primeiro widget do topo da tabela.
- [ ] **Step 2:** Chamar `gp_ui_register` em `WINDOWSTRING` e `WINDOWIMAGE` com o retângulo já calculado (`e,f` até `script_temp_e,script_temp_f`).
- [ ] **Step 3:** Em `soulfu.c`, chamar `gp_ui_frame_begin()` antes de rodar os scripts de janela do quadro, `gp_ui_update()` depois do `input_update`, e `gp_ui_draw_focus()` por último na camada de interface. Moldura: retângulo de 2 px, cor branca com alfa 200, desenhado só se `gp_ui_active`.
- [ ] **Step 4:** `gp_ui_active` = `!main_game_active` por enquanto. Qualquer evento de movimento do mouse real (`SDL_MOUSEMOTION`) desliga `gp_ui_active` até a próxima entrada do gamepad (movimento, botão ou D-pad).
- [ ] **Step 5:** Manual na tela inicial: D-pad/stick move o destaque entre os botões da tela; mouse real apaga o destaque. Anotar o que ficou sem destaque para as Tasks 8-9.
- [ ] **Step 6: Commit** — `feat: gamepad focus navigation (registry and movement)`

---

### Task 7: Clique sintético, voltar e abas

**Files:**
- Modify: `source/gamepad.c`, `source/input.c`

**Interfaces:**
- Consumes: Task 6.
- Produces: `void gp_ui_apply_input(void)` chamada em `input_update` antes de `mouse_last_object = mouse_current_object`; lê A/B/LB/RB do gamepad quando `gp_ui_active`.

- [ ] **Step 1:** Quadro N (A apertado): `mouse_x/y` = centro do widget focado; quadro N+1: `mouse_pressed[BUTTON0] = TRUE` e `mouse_down[BUTTON0] = TRUE`; quadro N+2: `mouse_unpressed[BUTTON0] = TRUE`, `mouse_down[BUTTON0] = FALSE`. (Um clique só vale com o hover do quadro anterior; por isso os dois quadros.)
- [ ] **Step 2:** B em `gp_ui_active` → `key_pressed[SDL_SCANCODE_ESCAPE]` por um quadro. LB/RB: sem ação por enquanto (aplicar quando houver abas, Task 9).
- [ ] **Step 3:** Enquanto o gamepad conduz o mouse sintético, ignorar `SDL_MOUSEMOTION` real só se o mouse não se moveu mais que 4 px desde o último sintético.
- [ ] **Step 4:** Manual: na tela inicial, A inicia/abre cada opção; B volta.
- [ ] **Step 5: Commit** — `feat: gamepad click and back in menus`

---

### Task 8: Sliders, listas e campos de texto

**Files:**
- Modify: `source/runsrc.c` (`WINDOWSLIDER` ~6124, `WINDOWMINILIST` ~5967, `WINDOWINPUT` ~6396, `WINDOWEMACS` ~6501), `source/gamepad.c`

**Interfaces:**
- Consumes: Task 6/7. Produces: `void gp_ui_slider_step(int dir)` e `unsigned char gp_ui_is_expanded_list` (lista aberta captura ↑/↓).

- [ ] **Step 1:** Registrar `WINDOWSLIDER` (`GP_KIND_SLIDER`), `WINDOWMINILIST` (`GP_KIND_LIST`), `WINDOWINPUT`/`WINDOWEMACS` (`GP_KIND_INPUT`).
- [ ] **Step 2:** Slider focado: ←/→ somam/subtraem 8 (de 0..255) no valor via `mouse_down` sintético na posição proporcional; segurar usa `gp_repeat_fire`.
- [ ] **Step 3:** Lista: A expande (clique); com a lista expandida ↑/↓ movem o `mouse_y` sintético item a item, A confirma, B cancela.
- [ ] **Step 4:** Campo de texto: A cria o foco de teclado com o mesmo clique de hoje; enquanto `last_input_object` estiver ativo, o gamepad não consome direções; B ou Start saem (enviar Enter).
- [ ] **Step 5:** Manual: resolução, volume, idioma e nome do arquivo de save em `WSETTING`/`WSAVE`.
- [ ] **Step 6: Commit** — `feat: gamepad sliders, lists and text fields`

---

### Task 9: Modo UI em jogo e convivência com `joy_mode`

**Files:**
- Modify: `source/gamepad.c`, `datadir/WSTATUS.SRC` (se preciso), `source/runsrc.c`

- [ ] **Step 1:** `gp_ui_active` = `!main_game_active || gp_ui_forced`. `gp_ui_forced` liga com Start (menu de escape) ou quando uma janela registra widgets e não é a do `WSTATUS`; desliga quando o registro, excluindo `WSTATUS`, ficou vazio por 30 quadros seguidos. Identificar a janela de HUD pelo arquivo do script da janela.
- [ ] **Step 2:** Enquanto `joy_mode` do `WSTATUS` estiver ativo, `gp_ui_apply_input` e `gp_ui_update` não consomem entrada.
- [ ] **Step 3:** Percorrer os menus em jogo — escape (`WFADER`), loja, mensagens (`WMESSAGE`), mapa (`WAUTOMAP`), salvar (`WSAVE`), moedas (`WMONEY`), livro (`WBOOK`), rede (`WNETMAP`/`WNETSTAT`): registrar widgets que faltarem (opcodes restantes: `WINDOWBOOK`, `WINDOWMEGAIMAGE`) e corrigir o que não navegar. LB/RB trocam de aba onde houver.
- [ ] **Step 4:** Manual: jogar uma sessão curta só com o controle: título, novo jogo, andar, lutar, abrir cada painel, pausar, salvar, sair.
- [ ] **Step 5: Commit** — `feat: gamepad UI mode in game`

---

### Task 10: Cursor virtual (reserva) e documentação

**Files:**
- Modify: `source/gamepad.c`, `CLAUDE.md`

- [ ] **Step 1:** Segurar L3: `gp_ui_cursor = TRUE`; stick esquerdo move `mouse_x/y` (velocidade proporcional ao desvio, limitada a `virtual_x/virtual_y`), A = `BUTTON0`, X = `BUTTON1`; funciona também fora de `gp_ui_active` (inclusive no mundo 3D). Soltar L3 devolve o controle ao foco / ao jogo.
- [ ] **Step 2:** Acrescentar em `CLAUDE.md` uma seção "Gamepad": mapeamento fixo, índices virtuais, `make test`, `gp_ui_register` e como adicionar um widget novo.
- [ ] **Step 3:** `make test` → OK; `make` → sem erro novo; sessão manual de ponta a ponta.
- [ ] **Step 4: Commit** — `feat: virtual cursor fallback and docs`

---

## Self-review (feito)

- **Cobertura da spec:** GameController e índices (T2), mapeamento fixo (T3), câmera e zoom (T4), painéis e Start (T5), foco, clique, sliders/listas/texto (T6-8), modo UI e `joy_mode` (T9), cursor L3 e docs (T10), lógica pura testada (T1). Hot-plug em T2. Qualquer controle navega menus: `gp_ui_apply_input` lê todos os `joystick_is_gamepad`.
- **Review Focus:** (1) e (2) em T2 (`REMOVED` chama `gamepad_release_all`, `ADDED` abre); (3) em T6 (foco resolvido por objeto/item a cada quadro); (4) em T6 passo 4 e T7 passo 3; (5) em T1 (zona morta testada) e T6 (`gp_repeat_fire`).
- **Lacuna conhecida:** sem controle físico, T2-T10 só têm verificação manual; os testes automáticos cobrem a lógica pura (T1).
