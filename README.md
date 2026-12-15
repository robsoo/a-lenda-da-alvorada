# 🌅 A Lenda da Alvorada

🇧🇷 Português · [🇬🇧 English](README.en.md)

Um jogo de aventura em pixel art, feito com carinho para ser jogado de verdade:
exploração, puzzles, chefes, segredos escondidos e uma heroína de chapéu de
cowboy. Nasceu como um joguinho de navegador, cresceu até virar um app nativo
do **Powkiddy V90**.

> *"Sofia, a noite não acaba..."*

Inspirado no jogo favorito do criador, **The Legend of Zelda: Link's Awakening** — uma homenagem feita por um fã, com identidade própria: a Sofia, o chapéu do avô e os Campos de Girassol ensolarados.

## Prints

|  |  |
|---|---|
| ![Campos de Girassol](screenshots/03-girassois.svg) | ![Lagoa das Estrelas](screenshots/02-lagoa-das-estrelas.svg) |
| ![Mapa](screenshots/05-mapa.svg) | ![Cavernas de Cristal](screenshots/04-cavernas.svg) |
| ![Prisma, a Tecelã](screenshots/06-prisma.svg) | ![Coração de Cristal](screenshots/01-coracao-de-cristal.svg) |

## A história

O **Cristal da Aurora** se partiu, e a noite se recusou a terminar. Sofia —
menina corajosa, de trança e pele morena clara — pega a espada do pai e o
**chapéu de cowboy herdado do avô**, que um dia guardou a vila, e parte para
reunir os fragmentos do cristal e trazer o amanhecer de volta.

No caminho ela encontra Dona Lina, Tomas, Marina, a ferreira Bia, o pescador
Rui, a Anciã Sora e o mercador Otto — e enfrenta guardiões, uma serpente do
lago, uma capitã pirata, a Rainha do Eclipse e muito mais. Depois do
amanhecer, a aventura continua pelos Campos de Girassol e pelas Cavernas de
Cristal.

## O jogo

- **72 salas** interligadas em um mundo linear e pré-arquitetado, estilo
  metroidvania: vila, floresta, templo, lago, porto, deserto de vidro, torre
  do eclipse, campos de girassol ensolarados e cavernas de cristal.
- **12 chefes** com portas seladas, golpes telegrafados, IA que lê a
  distância, varia os ataques, faz fintas e entra em fúria — cada um concede
  um poder permanente (Giro da Aurora, Pele de Pedra, Lâmina de Luz, Maré
  Serena, Reflexo Perfeito e outros).
- **Mapa estilo metroidvania** com nomes dos locais, pontos de interesse
  (lojas, NPCs, checkpoints, chefes, baús) e a Sofia marcada onde você está.
- **Salas secretas** de verdade: sem contorno e sem dica de localização no
  mapa. Só um jinglezinho e brilhinhos no ar quando você entra numa sala que
  esconde alguma coisa... o resto é com você. 😉
- **Itens e equipamentos**: bumerangue que atordoa, arco com flechas de fogo
  e de gelo, bombas, gancho de corrente, capa do vento, martelo de pedra,
  lanterna, botas de gelo, escudos reforçado e espelhado — e uma certa capa
  que só quem explora bem encontra.
- **Puzzles variados**: blocos e botões, cristais, sinos, espelhos de luz,
  placas de peso em sequência, gelo deslizante e mais.
- **Modo Crepúsculo**: campanha remixada e mais difícil, com cronômetro e
  save próprio, para quem já zerou e quer sofrer um pouquinho.
- **Arena dos Chefes**: boss rush contra todos os 12 chefes, com cura entre
  as lutas.
- **Visual de entardecer**: paleta âmbar e violeta, vagalumes, pixel art
  detalhada estilo 16-bit — e os Campos de Girassol ensolarados, em contraste.
- **Música e efeitos sintetizados**, diálogos em português e inglês,
  qualquer botão avança as falas, e o **Continuar** volta exatamente de onde
  você parou.

## Controles (Powkiddy V90)

| Botão | Função |
|---|---|
| Direcional | Andar / navegar nos menus |
| **Y** | Espada (segurar e soltar = Giro da Aurora) |
| **A** | Usar item / falar / interagir / confirmar |
| **B** | Rolar (esquiva com invencibilidade breve) / voltar |
| **X** | Trocar item equipado |
| **L** | Trocar tipo de flecha (normal / fogo / gelo) |
| **R** | Defender com o escudo (segurar) |
| **Select** | Abrir o mapa |
| **Start** | Pause |
| **Select + Start** | Salvar e sair |

O escudo também bloqueia projéteis frontais sozinho, sem apertar nada — mas
não protege as costas. Fica a dica.

## Como instalar no Powkiddy V90 (MiyooCFW)

1. Baixe o pacote do jogo na página de **Releases** deste repositório e
   descompacte o zip.
2. Copie a pasta `games/lenda-auralia/` para a pasta `games/` do cartão de
   memória.
3. Copie o arquivo de atalho para `gmenu2x/sections/games/` no cartão.
4. Ligue o V90, abra o menu de jogos e escolha **A Lenda da Alvorada**.

Para atualizar de versão, é só copiar por cima da instalação atual — o seu
save é mantido. Não precisa mexer no firmware: para desinstalar, apague a
pasta e o atalho.

## Como compilar

### Versão V90 (`v90/`)

Requer a toolchain Miyoo static-uClibc (imagem Docker
`miyoocfw/toolchain-static-uclibc`). Aponte `MIYOO` para a raiz da toolchain
extraída (ou `/opt/miyoo` dentro do Docker oficial):

```sh
cd v90
make MIYOO=/caminho/para/a/toolchain   # gera lenda-auralia.elf (ARM, estático)
make test                              # build desktop + validação + selftest
```

O jogo roda em SDL 1.2 sobre framebuffer: resolução lógica de 160×120
ampliada ×2 com nearest-neighbor para a tela de 320×240, preservando a pixel
art sem borrão.

## Versões

- **Powkiddy V90 (nativa)** — a versão completa: 72 salas, 12 chefes, mapa,
  Modo Crepúsculo e Arena. Código em [`v90/`](v90/).
- **Web** — a mesma aventura no navegador, com controles de teclado e toque.
- **Plataforma 2D** — uma sequência em estilo plataforma, com os mesmos
  personagens, está em desenvolvimento. 👀

## Créditos

- **Criado por Robson** — fã de Zelda, designer, diretor e
  testador oficial de cada versão no seu V90.
- **Muse** — parceiro de criação: programação, pixel art e música.
- **Menção honrosa ao Gemini**, que criou a primeira versão do jogo, da qual
  tudo isso nasceu.

Feito para ser jogado e zerado por qualquer pessoa. Se você encontrar uma
sala secreta, não conte para ninguém onde fica. 🤫
