# Suporte completo a controle moderno (gamepad)

Status: aguardando aprovação. Projeto em duas etapas.

## Intenção

Poder jogar SoulFu do início ao fim num controle moderno (Xbox / PlayStation / Switch), sem teclado nem
mouse: andar, lutar, mover a câmera (horizontal e vertical), abrir cada painel de personagem e navegar por
todos os menus, dentro e fora da partida. Campos de texto continuam usando o teclado físico.

## Objetivos

- Controle reconhecido pelo nome dos botões (A/B/X/Y, LB/RB, LT/RT, sticks, D-pad), igual em qualquer modelo.
- Stick direito move a câmera (giro e inclinação vertical, analógico). Hoje só existe giro/zoom por botão.
- Um atalho por painel do `WSTATUS.SRC` (`gem0`..`gem3`), em vez do combo "segurar Items + direção".
- Navegação por foco em **todos** os menus, sem reescrever os `.SRC` um a um.
- Cursor virtual no stick como reserva, para o que o foco não alcança.

## Não-objetivos

- Tela de remapeamento para o gamepad (o mapeamento do gamepad é fixo nesta versão).
- Teclado na tela.
- Controlar as ferramentas de desenvolvimento (`WMODELER`, `WROOMER`, `WTRACKER`, etc.).
- Mudar o comportamento atual de teclado, mouse ou joystick antigo.

## Anti-objetivos (seria fracasso mesmo que "funcione")

- Quebrar o formato de `CONFIG.DAT` (jogadores já configurados perderiam a configuração).
- Exigir mudança em dezenas de scripts `.SRC` para cada menu novo.
- Navegação que "pula" para widgets inesperados a ponto de o cursor virtual virar o jeito normal de usar.

## Como é hoje (fatos verificados)

- [input.c](../../../source/input.c) usa a API antiga `SDL_Joystick`. Só os eixos 0 e 1 são lidos
  ([input.c:558-575](../../../source/input.c#L558)); D-pad como "hat", gatilhos e stick direito são ignorados.
- Até `MAX_JOYSTICK_BUTTON` = 16 botões por controle; cada jogador tem 9 funções
  (`PLAYER_DEVICE_BUTTON_*`, [soulfu.h:116](../../../source/soulfu.h#L116)), gravadas em `CONFIG.DAT`
  (`256 + (jogador<<5)`).
- Câmera por joystick reaproveita os botões de direção para zoom e giro
  ([input.c:973](../../../source/input.c#L973)); não há inclinação vertical. Teclado: `+`/`-` e `7`/`9` do
  teclado numérico.
- Painéis do status ([WSTATUS.SRC](../../../datadir/WSTATUS.SRC)): `gem0` pontos de nível, `gem1`, `gem2`
  equipamento, `gem3` inventário/loja. No joystick: Items abre o inventário; Items segurado + Left/Right/Special1
  abre `gem0/1/2` (linhas ~1495-1520). Há um `joy_mode` próprio para mover itens.
- Toda a interface é desenhada por poucos opcodes em [runsrc.c](../../../source/runsrc.c):
  `WINDOWSTRING` (~5942), `WINDOWMINILIST` (~5967), `WINDOWSLIDER` (~6124), `WINDOWIMAGE` (~6217),
  `WINDOWINPUT` (~6396), `WINDOWEMACS` (~6501), `WINDOWBORDER` (~5820). Cada um calcula seu retângulo e
  compara com `mouse_x/mouse_y`, marcando `mouse_current_object/item`; um clique só vale se
  `mouse_last_object/item` apontar para o mesmo widget (hover no quadro anterior).

## Abordagens consideradas

- **A. Foco espacial no motor** (escolhida). Widgets registram retângulos a cada quadro; D-pad/stick move o
  foco para o vizinho na direção; A clica. Funciona para todos os menus sem tocar nos scripts. Custo: heurística
  pode escolher mal em layouts densos; sliders/listas/arrastar precisam de regra própria.
- **B. Cursor virtual no stick** (reserva). Barato e universal, mas impreciso. Mantido só como saída (L3).
- **C. Ordem de foco escrita à mão em cada `.SRC`.** Mais polido, 30+ arquivos. Descartada.

## Design

### Etapa 1 — camada de controle

1. Trocar a abertura por `SDL_GameController` quando `SDL_IsGameController(i)`; manter o caminho
   `SDL_Joystick` atual para dispositivos que o SDL não reconhece.
2. O gamepad preenche os mesmos arrays `joystick_button_*` / `joystick_position_xy`, com índices virtuais
   fixos (16 cabem exatamente): A, B, X, Y, LB, RB, Back, Start, L3, R3, D-pad ↑↓←→, LT, RT (gatilhos como
   botão digital, limiar ~50%). Assim o resto do motor não muda e `CONFIG.DAT` continua válido.
3. Novo estado: `joystick_camera_xy[MAX_JOYSTICK][2]` (stick direito, -1..1, zona morta como `JOY_TOLERANCE`).
   Em [input.c](../../../source/input.c), perto da câmera por joystick: X → `camera_rotation_add_xy[X]`,
   Y → `camera_rotation_add_xy[Y]` (sinal conforme o mouse, linha 919), proporcional ao valor e a
   `main_frame_skip`. Zoom: LT/RT (ou R3; decisão do construtor, ver abaixo).
4. Mapeamento fixo do gamepad (proposta, ver "Decisões minhas"): stick esquerdo anda; A/B/X/Y = as quatro
   ações atuais (`LEFT`, `RIGHT`, `SPECIAL1`, `SPECIAL2`); LB = Items (inventário); D-pad ←/→/↑/↓ abre
   `gem0`/`gem1`/`gem2`/`gem3`-equivalentes dos outros painéis; Start = menu de pausa.
5. Hot-plug (`SDL_CONTROLLERDEVICEADDED/REMOVED`): ao menos não travar; ideal reabrir automaticamente.

### Etapa 2 — navegação por foco nos menus

1. **Registro de widgets.** Em cada opcode de widget acima, quando há retângulo e `mouse_current_*` seria
   marcado, acrescentar o retângulo, o tipo e (`current_object_data`, `current_object_item`) a uma lista
   de foco do quadro (limpa a cada quadro, janelas em ordem de profundidade; só a janela mais ao topo
   que seja modal, ou a mais ao topo em geral, recebe foco).
2. **Movimento.** Direção do D-pad/stick esquerdo (com repetição ao segurar) → escolhe o widget cujo centro
   é o mais próximo naquele semieixo (pontuar distância ao longo do eixo + penalidade lateral). Mantém o
   último foco se a lista mudar e o widget ainda existir.
3. **Ações.** A = clique: no quadro N pôr `mouse_x/y` no centro do widget focado (hover), no quadro N+1
   ligar `mouse_pressed[BUTTON0]` (e `mouse_down`) por um quadro e soltar. B = fechar/voltar (equivalente ao
   botão de fechar da janela do topo, ou `ESC`). LB/RB = trocar de aba onde houver. Sliders: ←/→ ajustam
   o valor. Listas (`MINILIST`): A expande, ↑/↓ escolhem, A confirma, B cancela. Campos de texto
   (`INPUT`/`EMACS`): A dá o foco de teclado como um clique; digitar no teclado físico; Enter/B saem.
4. **Quando está ativo.** Modo "UI" ligado enquanto houver menus de tela cheia (título, salvar/carregar,
   configurações, loja, mensagens) ou quando o jogador abre o menu de pausa. Em jogo normal os controles de
   jogo têm prioridade e a HUD não captura foco. Qualquer movimento do mouse real desliga o destaque; qualquer
   entrada do gamepad o religa.
5. **Convivência com o que já existe.** Enquanto `joy_mode` do `WSTATUS` estiver ativo (inventário, arrastar
   itens), a navegação nova fica suspensa para essa janela.
6. **Destaque visual.** Moldura simples ao redor do widget focado, desenhada pelo motor.
7. **Reserva (B).** Segurar L3: stick esquerdo move `mouse_x/y` livremente (A = botão esquerdo, X = direito),
   inclusive no mundo 3D. Soltar volta ao foco.

## Ordem de entrega

1. Etapa 1 inteira (testável sozinha: andar, câmera, atalhos de painel).
2. Etapa 2: tela inicial e configurações primeiro (poucos widgets), depois salvar/carregar, depois menus em jogo.

## Restrições e cuidados

- Um único `soulfu.c` que inclui todos os `.c`: compilar só com `make`.
- 64 bits: não colocar ponteiros em campos de 4 bytes; usar os helpers do `arena.c`.
- `float` negativo → `unsigned` satura em arm64; passar por `int` antes.
- Tela com letterbox/HiDPI: coordenadas de mouse sintético ficam no espaço do jogo (`virtual_x/y`), sem
  passar por `display_window_to_game_*`.
- Não dá para validar por completo sem um controle físico; incluir `log_message` com o nome e o mapeamento
  detectado, e eventos de botão em modo debug, para o usuário conferir.

## Decisões minhas (marcadas para você conferir)

- Mapeamento fixo do gamepad e sem tela de remapeamento (mantém `CONFIG.DAT` intacto).
- Gatilhos como botões digitais; zoom por LT/RT.
- D-pad abre os painéis; LB = inventário; Start = pausa.
- Modo UI automático nas telas fora do jogo; pausa abre o modo UI em jogo.
- Qualquer controle conectado pode navegar menus (não só o do jogador 1).

## Deixado para o construtor

- Heurística exata de "vizinho mais próximo", repetição de direção, aparência da moldura.
- Quais janelas são modais e como detectar "janela do topo".
- Nomes finais dos painéis `gem0..gem3` e qual botão abre cada um (conferir contra `StringLanguage`).
- Sensibilidade e curva do stick da câmera.
