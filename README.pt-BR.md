# Bakugan: Battle Brawlers — Recompilação de PS3 para Windows, Linux e iOS

<p align="center">
  <img src="docs/images/mainscreen.png" alt="Tela principal" width="100%">
</p>
<p align="center">
  <img src="docs/images/arena-ventus.png" alt="Arena Ventus" width="49%">
  <img src="docs/images/arena-pyrus.png" alt="Arena Pyrus" width="49%">
</p>

Recompilação estática do jogo de PlayStation 3. Roda nativamente no **Windows x64** com Direct3D 12, no **Linux** via AppImage e Proton, e no **iOS** (iOS/iPadOS 17+) com ARM64 e Metal.

Use uma cópia do seu próprio disco de PS3. A v1.5.3.5 oferece suporte a **PAL (`BLES00758`)** e **NTSC-U (`BLUS30356`)** em formato ISO ou como pasta `PS3_GAME` extraída.

[Baixar v1.5.3.5](https://github.com/Mauryln/Bakugan-Battle-Brawlers-PS3-recomp/releases/tag/v1.5.3.5) · [iOS](README.pt-BR.md#ios-17-metal) · [RecompLauncher](https://recomplauncher.com/game/bakugan-battle-brawlers-ps3-recomp) · [English](README.md) · [Español](README.es.md)

> [!TIP]
> **Já disponível no iOS!** Bakugan: Battle Brawlers roda nativamente no iOS e iPadOS 17+ com ARM64 e Metal. Baixe o [IPA de iOS v1.0.18](https://github.com/Mauryln/Bakugan-Battle-Brawlers-iOS-recomp/releases/tag/v1.0.18) e crie seu próprio `romfs.img` com o [ROMFS Builder](https://mauryln.github.io/Bakugan-Battle-Brawlers-iOS-recomp/). Veja [iOS](#ios-17-metal).

[![Desenvolvedor verificado na RecompStore](https://recompstore.com/assets/press/verified-dark.svg)](https://recompstore.com/dev/mauryln)

[![Disponível no RecompLauncher](https://recomplauncher.com/assets/press/launcher/badge-dark.svg)](https://recomplauncher.com/game/bakugan-battle-brawlers-ps3-recomp)

[Novidades](docs/RELEASE_1.5.3.5.md) · [VirusTotal (0 detecções)](README.pt-BR.md#sha-256--virustotal-v1535) · [Requisitos do sistema](README.pt-BR.md#requisitos-do-sistema) · [Guia de instalação](README.pt-BR.md#instalação-e-como-jogar) · [Controles e Sixaxis](README.pt-BR.md#controles-e-sixaxis) · [Guia de Mods](docs/MODDING_GUIDE.md) · [Créditos](README.pt-BR.md#agradecimentos-e-créditos)

---

## Visão Geral do Projeto

[Bakugan: Battle Brawlers](https://pt.wikipedia.org/wiki/Bakugan:_Battle_Brawlers) (2009) foi lançado originalmente de forma exclusiva para consoles e nunca recebeu um port oficial para PC. Este projeto recompila estaticamente o código binário **PPU (CPU)** e **SPU (DSP)** da versão de PlayStation 3 para código C++ otimizado para Windows x64 usando o toolkit **[PS3Recomp](https://github.com/sp00nznet/ps3recomp)**, vinculado a um runtime HLE leve que traduz as chamadas de sistema para **Direct3D 12**, **WASAPI** e threads nativas do Windows.

O jogo é **completamente jogável do início ao fim**: modo história, tutoriais, arenas de batalha, minijogos de cartas, cenas, vídeos FMV, multijogador (até 7 portas) e sistema de salvar/carregar funcionam nativamente.

---

## iOS (17+, Metal)

A mesma recompilação de PS3 agora roda nativamente no **iOS** (ARM64 + Metal) através de [Bakugan-Battle-Brawlers-iOS-recomp](https://github.com/Mauryln/Bakugan-Battle-Brawlers-iOS-recomp). A primeira versão para iOS é a **v1.0.18 (27)** e oferece suporte ao disco europeu **BLES00758**.

> [!NOTE]
> **Para instruções detalhadas, assinatura, uso do ROMFS Builder, solução de problemas e código-fonte, acesse o repositório dedicado do iOS: [Bakugan-Battle-Brawlers-iOS-recomp](https://github.com/Mauryln/Bakugan-Battle-Brawlers-iOS-recomp).**

- **Download:** [`Bakugan-Battle-Brawlers-iOS-1.0.18.ipa`](https://github.com/Mauryln/Bakugan-Battle-Brawlers-PS3-recomp/releases/download/v1.5.2.7/Bakugan-Battle-Brawlers-iOS-1.0.18.ipa) (também disponível na [release iOS v1.0.18](https://github.com/Mauryln/Bakugan-Battle-Brawlers-iOS-recomp/releases/tag/v1.0.18)).
- **Requisitos:** iOS ou iPadOS 17 ou superior, sua própria cópia legal do disco `BLES00758` e um perfil de assinatura que suporte os [entitlements necessários](https://github.com/Mauryln/Bakugan-Battle-Brawlers-iOS-recomp/blob/main/ios/native/Bakugan.entitlements) (endereçamento virtual estendido e memória estendida). O IPA não é assinado e não inclui dados do jogo.
- **Crie seu `romfs.img`:** Abra o [ROMFS Builder](https://mauryln.github.io/Bakugan-Battle-Brawlers-iOS-recomp/) no Chrome ou Edge para desktop, selecione seu arquivo ISO ou pasta `PS3_GAME`, baixe o `romfs.img` e copie-o no app Arquivos para **No Meu iPhone / iPad → Bakugan Battle Brawlers**.
- **Recursos:** renderização em 720p/1080p/1440p, upscaling MetalFX opcional, filtragem anisotrópica 16×, controles por toque ou controle físico, Sixaxis por giroscópio ou analógico direito e backup de saves pelo app Arquivos.

---

## Novidades e Correções (v1.5.3.5)

[Notas da v1.5.3.5](docs/RELEASE_1.5.3.5.md) · [v1.5.3.4](docs/RELEASE_1.5.3.4.md) · [v1.5.3.3](docs/RELEASE_1.5.3.3.md) · [v1.5.3.2](docs/RELEASE_1.5.3.2.md) · [v1.5.3.1](docs/RELEASE_1.5.3.1.md) · [v1.5.3](docs/RELEASE_1.5.3.md) · [v1.5.2.9](docs/RELEASE_1.5.2.9.md) · [v1.5.2.7](docs/RELEASE_1.5.2.7.md) · [v1.5.2.5](docs/RELEASE_1.5.2.5.md) · [v1.5.2](docs/RELEASE_1.5.2.md) · [v1.5.1](docs/RELEASE_1.5.1.md) · [hotfix v1.5.1.1](docs/RELEASE_1.5.1.1.md) · [v1.4.0](docs/RELEASE_1.4.0.md) · [v1.3.6](docs/RELEASE_1.3.6.md) · [v1.3.5](docs/RELEASE_1.3.5.md) · [v1.3.0](docs/RELEASE_1.3.0.md)

> [!NOTE]
> **Roadmap e contato:** Por enquanto, as próximas melhorias serão pensadas de acordo com o que a comunidade quiser.
>
> Se você quiser integrar um mod ou sugerir alguma melhoria para o jogo, pode entrar em contato comigo pelo **[Discord (`@maurylm`)](https://discord.com/users/291732408657510400)** ou **[X (Twitter) @Maurylmn](https://x.com/Maurylmn)**.

### Destaques da v1.5.3.5 (Hotfix de mods)

- **Seletor HD em `bundled_mods\alice_hal_g\hd_textures` (`rsx_d3d12_backend.c`):** varredura de `%PS3_EXTRA_PLAYERS%\hd_textures` e `<exe_dir>\bundled_mods\*\hd_textures` para aplicar automaticamente os 7 arquivos `.hdp` 4K do seletor.
- **Alice e Hal-G + Female MC (`0x000576C0`):** encadeado `bakugan_extra_player_load` antes de `refresh_player_model_slots` (`extra_players_hooks.inc` + `mc_bridge.cpp`) para carregar corretamente Alice e Hal-G junto com a Female MC.
- **Compatibilidade da Female MC 1.3.4 em `>= 1.5.3.4` (`mod_catalog.h` + `player_config.cpp`):** `is_port_compatible()` e `pal_pack()` agora aceitam `>= 1.5.3.4` e exportam `PS3_MOD_FEMALE_MC=1`.

### Destaques da v1.5.3.4

- **Grande melhoria de desempenho e logs silenciosos no Release:** fast-path em `vm_write`, coerência SPU inline, worker SPSC assíncrono de vertex-fetch, pré-aquecimento paralelo de cache frio PSO/FP e logs diagnósticos em caminhos quentes (`[FRAME]` / `[flow]` stderr) desativados por padrão no Release.
- **Compatibilidade total EU (`BLES00758`) / US (`BLUS30356`) e auto-update de mods:**
  - Removida a restrição `pal &&` em `player_config.cpp` para que **White Naga** e **Alice & Hal-G** funcionem tanto em EU quanto em US pelo launcher.
  - `launcher.cpp` agora respeita `entry.pal_only` para downloads e auto-updates (`white_naga`, `alice_hal_g`, `anime_cards` e `female_mc` v1.3.4+ no US) e detecta atualizações de cópias em `bundled_mods\` via `player::pal_pack()`.
  - Hooks de **Alpha Hydranoid** (`text_manager_get_text`, `func_0026D1B0`, `func_0026D3B4`) habilitados também no US.
- **Correção de mouse e teclado (Game Options):** corrigido o clique esquerdo nas setas `<` e `>` no menu de opções de partida (`CRuleTask`) com mouse e teclado ativos.
- **Female MC v1.3.4, Alpha Hydranoid e Arena Enhancement v1.5:**
  - **Female MC:** agradecimentos especiais a **`@nsyds0096`** (Discord) e **`lunaway024`** (obrigado a `lunaway024` por apontar que os designs anteriores não encaixavam e enviar seus próprios designs para o mod).
  - **Alpha Hydranoid** (pacote separado): contribuição de **`brotherjeppa2320`** (carta: [Pinterest](https://mx.pinterest.com/pin/61080138757559888/) · esfera 3D: [Cults3D](https://cults3d.com/es/modelo-3d/juegos/anime-accurate-alpha-hydranoid)).
  - **Arena Enhancement v1.5:** `BakuganArena.dll` atualizado.

| Alpha Hydranoid (Loja) | Novos visuais Female MC v1.3.4 |
| --- | --- |
| ![Alpha Hydranoid](docs/images/v1.5.3.4/alpha_hydranoid_shop.webp) | ![Female MC v1.3.4](docs/images/v1.5.3.4/female_mc_outfits_134.webp) |

### Destaques da v1.5.3.3

- **Salvamento automático silencioso e recuperação após fechamentos:** salvamento em segundo plano acionado por eventos (cutscenes, vitórias em batalha, compras na loja e edições de deck) com gravação atômica, backups e avisos de recuperação traduzidos.
- **ABI nativa de plugins em processo v1 (`BakuganArena.dll`):** carrega diretamente dentro do jogo sem injeção remota, incluída de forma opcional e totalmente compatível com `female_mc`.
- **White Naga v1.3 e Female MC v1.1:** White Naga atualizado com VFX e SFX do raio da Fase 2 corrigidos, e Female MC independente e atualizável (roupas, cabelos e acessórios GLB nativos mais 137 vozes); agradecimento especial a **`@nsyds0096`** (Discord) pelo modelo do White Naga e pelos designs de roupas da Female MC.
- **Português do Brasil (`pt-br` v1.3) para PAL e NTSC-U:** pacote completo de tradução agora compatível com `BLES00758` e `BLUS30356`, com correção UTF-8 nas legendas; obrigado ao **Placionda** ([YouTube](https://www.youtube.com/@placionda)).
- **Catálogo remoto de mods pronto para GameBanana:** catálogo gerenciado via Git substituindo o Backblaze B2, com verificação automática de atualizações ao iniciar e validação SHA-256.
- **Correções de estabilidade, Linux e 21:9:** maior margem de memória (254 MB) para sessões longas, correção temporária de centralização 16:9 em monitores ultrawide 21:9, ajuste automático de `vkd3d` e instalador completo do pacote HD no Linux, além de suporte a controles com `gamecontrollerdb.txt`.

| White Naga v1.3 | Female MC v1.1 | Salvamento automático silencioso |
| --- | --- | --- |
| ![White Naga v1.3](docs/images/v1.5.3.3/white_naga_showcase.webp) | ![Female MC v1.1](docs/images/v1.5.3.3/female_mc_showcase.webp) | ![Salvamento automático silencioso](docs/images/v1.5.3.3/autosave_showcase.webp) |

### Suporte Completo a Mods e Gerenciador Modular

O `BakuganLauncher.exe` conta com um **gerenciador de mods** conectado ao [catálogo de mods no GitHub](https://github.com/Mauryln/Bakugan-Battle-Brawlers-PS3-Mods). Novos mods podem ser adicionados facilmente: o launcher detecta, baixa, verifica via SHA-256, instala, atualiza, ativa ou remove tudo em um clique **sem precisar atualizar o launcher**. Você também pode colocar texturas personalizadas em `mods/custom_textures` (funciona mesmo com Texturas HD desativado).

![Gerenciador de mods no BakuganLauncher v1.5.3](docs/images/v1.5.3/launcher-mods.png)

| White Naga jogável | Hal-G na Arena de Batalha | Alice na Arena de Batalha |
| --- | --- | --- |
| ![White Naga jogável](docs/images/v1.5.3/white-naga.jpg) | ![Hal-G na Arena de Batalha](docs/images/v1.5.3/hal-g-arena.jpg) | ![Alice na Arena de Batalha](docs/images/v1.5.3/alice-arena.jpg) |

### Mods Incluídos e Disponíveis na v1.5.3

- **White Naga jogável (PAL `BLES00758` e NTSC-U `BLUS30356`).** Incluído por padrão no instalador (`bundled_mods/`) e atualizável pela aba **Mods**. Adiciona o White Naga (Darkus, espécie 66, espaço 38 da loja, 500 BP, 470 G) com esfera própria, animação de abertura, retrato e seletor de 6 atributos.
- **Alice e Hal-G jogáveis (PAL `BLES00758` e NTSC-U `BLUS30356`).** Incluídos por padrão no instalador (`bundled_mods/`) e atualizáveis em **Mods**. Adiciona Alice e Hal-G como personagens selecionáveis na Arena de Batalha com vozes.
- **Modos de dificuldade (`Hard`, `Nuzlocke`, `Randomlock`).** Regras de desafio alternativas disponíveis em **Mods** e na RecompStore, salvas em um arquivo separado sem alterar seu save (você pode voltar para **Normal** quando quiser). Também suporta atualizações externas via `BakuganChallenge.dll` pelo catálogo de mods.
- **Cartas do anime e texturas personalizadas.** Seletor **Cartas do anime** (**Original**, **Anime** ou **Anime HD**, ambos com a frente da Carta Portal), cópia offline e atualizações em **Mods**, além de suporte genérico em `mods/custom_textures`.
- **Pacote de Texturas HD 2.1 (~503 MB).** Pacote 4K atualizado para interface 2D, fontes, retratos e planos de fundo.
- **Trilha Sonora de Nintendo DS (~265 MB) e Save Editor 1.1 (~11 MB).** Instale, atualize ou remova diretamente pela aba **Mods**.
- **Multijogador Online (Beta) — Em breve.** Visível na lista de mods, porém desativado até a conclusão dos testes.

### Melhorias de Qualidade de Vida (QoL) e Atualizador

- **Seletor de 6 atributos do Preyas.** Substitui a roleta aleatória do Preyas por um seletor determinístico 2×3 com todos os seis atributos e retratos pré-carregados.
- **Atualizador interno completo do jogo.** O `BakuganLauncher.exe` verifica o GitHub Releases, baixa a atualização, valida o SHA-256 e instala automaticamente em um clique (desativado no RecompLauncher).
- **Lembrar caminho do `EBOOT.elf`.** Escolha seu dump uma única vez e o launcher lembra o caminho (`Game/Path`).
- **Pasta de dados personalizada.** Mova saves, `player.ini`, mods e cache de shaders para fora de `C:\` em **Pasta de dados…**.
- **Pular vídeos iniciais.** Opção **Pular vídeos iniciais** (`SkipIntro`) para ir direto à tela de título/saves.

### SHA-256 · VirusTotal (v1.5.3.5)

Todos os oito artefatos de Windows registraram **0 detecções (`0/XX`)** no VirusTotal API v3. O AppImage de Linux é publicado junto com eles.

| Arquivo | Bytes | Checksum PE | SHA-256 | VirusTotal |
| --- | ---: | --- | --- | ---: |
| `Bakugan-Battle-Brawlers-Recomp-1.5.3.5-win64.zip` | 126,102,571 | — | `658fa63fab8c599a881c25a43e7281732f3af1a1c5ae109f9f5646caf3a58925` | [0/64](https://www.virustotal.com/gui/file/658fa63fab8c599a881c25a43e7281732f3af1a1c5ae109f9f5646caf3a58925) |
| `Bakugan-Battle-Brawlers-Recomp-1.5.3.5-x86_64.AppImage` | 114,436,600 | — | `ccf1e9e4310a1a2d4b3c0da4e284149ff945dd58905ec667181c81b27c28fcc7` | Linux AppImage |
| `BakuganSetup.exe` *(reutilizado da 1.5.3.4)* | 86,016 | `0x0001EDCA` | `593d469034f0353cb14857dfa623a80daebc2d2f95ff91f4a1d95a273321ee18` | [0/67](https://www.virustotal.com/gui/file/593d469034f0353cb14857dfa623a80daebc2d2f95ff91f4a1d95a273321ee18) |
| `BakuganLauncher.exe` | 956,928 | `0x000F3577` | `95fc6619d69f6018c3d1298d6e03f546cf3d64d724e97ec32a01f7e6adf90380` | [0/70](https://www.virustotal.com/gui/file/95fc6619d69f6018c3d1298d6e03f546cf3d64d724e97ec32a01f7e6adf90380) |
| `BakuganRecomp.exe` | 60,973,056 | `0x03A35F90` | `37c4299ec1ec621d483ce45d5e445c182dc7f3d550beb2dccc1967a2eb063444` | [0/60](https://www.virustotal.com/gui/file/37c4299ec1ec621d483ce45d5e445c182dc7f3d550beb2dccc1967a2eb063444) |
| `BakuganRecomp-US.exe` | 60,973,056 | `0x03A2F899` | `8f7f03c97541f20c69bcd98bc5af742a0edb6af1e2959a90e8a274b0c2e5c872` | [0/69](https://www.virustotal.com/gui/file/8f7f03c97541f20c69bcd98bc5af742a0edb6af1e2959a90e8a274b0c2e5c872) |
| `Uninstall.exe` *(reutilizado da 1.5.3.4)* | 40,960 | `0x0000B6B7` | `d6b2c16a11fcb0f85898824f94896bcdc5a2260cef053436c893173120439e7b` | [0/70](https://www.virustotal.com/gui/file/d6b2c16a11fcb0f85898824f94896bcdc5a2260cef053436c893173120439e7b) |
| `BakuganArena.dll` *(reutilizado da 1.5.3.4)* | 417,792 | `0x00069E7C` | `99591ae4cb7aba2d9f2c24cc6ca0ffcf55a039ef65840d6d9be6889b2b46cd85` | [0/70](https://www.virustotal.com/gui/file/99591ae4cb7aba2d9f2c24cc6ca0ffcf55a039ef65840d6d9be6889b2b46cd85) |
| `BakuganThemes.dll` *(reutilizado da 1.5.3.4)* | 28,672 | `0x00010315` | `b29b2ade90802507f2eb3bbd1244e3dc787c130a1f9b4f027d62c802fef1d7f8` | [0/65](https://www.virustotal.com/gui/file/b29b2ade90802507f2eb3bbd1244e3dc787c130a1f9b4f027d62c802fef1d7f8) |

### Efeitos ambientais e partículas nas seis arenas (v1.5.2.9)

O calor ondula o ar em **Pyrus**, gotas de água respingam na tela em **Aquos**, rajadas de vento atravessam **Ventus** e poeira sobe em **Subterra**. Em **Darkus**, uma sombra circular se fecha aos poucos ao redor da ação. Em **Haos**, faíscas douradas iluminam a arena, e o desfoque radial original retorna quando um Bakugan ruge. A mira continua nítida.

| Aquos · Respingos de água | Subterra · Poeira | Darkus · Sombra circular |
| --- | --- | --- |
| ![Gotas de água na arena de Aquos](docs/images/v1.5.2.9/arena-aquos.webp) | ![Poeira suspensa ao mirar em Subterra](docs/images/v1.5.2.9/arena-subterra.webp) | ![Sombra circular ao redor da mira em Darkus](docs/images/v1.5.2.9/arena-darkus.webp) |

### Mais novidades da v1.5.2.9

- **Cutscenes e sombras.** Cenas em tempo real rodam no ritmo nativo e mantêm o áudio sincronizado. O jogo compila shaders com DXC e recorre ao FXC se necessário. Também foram corrigidas falhas nas sombras dos personagens e pequenos defeitos em texturas e no HUD.
- **Mods.** Abra **Mods** no `BakuganLauncher.exe` para baixar, instalar ou remover a **trilha sonora de Nintendo DS** (~265 MB) e o **Save Editor 1.1** (~11 MB). O tema dos menus toca em loop completo. Se faltar alguma faixa, toca a original de PS3. Vozes e efeitos sonoros são mantidos. Feche o jogo antes de editar um save.
- **Controles ao rolar.** Pressione **Cruz/A** para pular. A estabilização do eixo vertical do giroscópio ajuda a evitar pulos acidentais. **Controles → Alternar R2** vem desativado por padrão. Segure **R2/RT** para controlar ou ative a opção para alternar com um toque.
- **Launcher e Recomp Store.** **Idioma do jogo** foi movido para **Tela e gráficos**, entre Fluidez de imagem e Texturas HD. O manifesto `recomplauncher.json` inclui a direção alternada e a opção de abrir o launcher antes de jogar.

**Vindo da v1.5.2?** Você também pode escolher entre 720p, 1080p (padrão), 1440p e 4K de resolução interna. A imagem permanece centralizada em 16:9 via HDMI. Inclui SMAA, geração de quadros FSR 3.1 em batalhas compatíveis e o pacote opcional de texturas HD 2.0.

#### v1.5.2.7

- **Áudio de cutscenes sincronizado.** Pausas longas no host (compilação de shaders/PSO, inicialização do FSR 3.1, troca de Frame Generation, redimensionamento da swap chain) pausam o consumo de áudio do guest e retomam no mesmo bloco, evitando dessincronização em cutscenes 3D.
- **Sombras corrigidas.** O viés de profundidade é limitado conforme a largura do shadow map: cabelo, pescoço e golas contra a luz não perfuram mais a sombra do personagem. Profundidade e sombras brutas usam filtro ponto e LOD bias 0. Cobre 720p, 1080p e 4K.
- **Todos os Bakugan nos seis atributos.** Todos os 38 espaços da loja aceitam Pyrus/Aquos/Subterra/Haos/Darkus/Ventus, com retratos reescritos em `D00.ARC` e geometria completa. Preyas, Angelo e Diablo continuam sendo vendidos em Aquos com seus atributos nativos de combate.
- **Minijogos corrigidos.** A Attribute Roulette do Preyas sempre recebe três atributos válidos e distintos com retratos pré-carregados; controles sem giroscópio agitam usando a leitura bruta do analógico direito sem mover o analógico visto pelo jogo.
- **Pacote HD e ícones de botões.** O pacote `.hdp` respeita o orçamento por modelo e publica tamanho e SHA-256; os ícones de botões do launcher, HUD e avisos seguem o dispositivo selecionado.
- **Aviso de atualização no launcher.** O `BakuganLauncher.exe` verifica a versão mais recente no GitHub e oferece a página de download sem travar a janela (desativado no RecompLauncher).

### Bakugan nos seis atributos

Direto da loja: a mesma espécie com sua cor, ícone e preço por atributo, pronta para qualquer deck.

| Dragonoid Aquos | Fortress Ventus | Gorem Darkus |
| --- | --- | --- |
| ![Dragonoid Aquos](docs/images/v1.5.2.7/dragonoid-aquos.webp) | ![Fortress Ventus](docs/images/v1.5.2.7/fortress-ventus.webp) | ![Gorem Darkus](docs/images/v1.5.2.7/gorem-darkus.webp) |

| Hydranoid Haos | Skyress Subterra | Tigrerra Pyrus |
| --- | --- | --- |
| ![Hydranoid Haos](docs/images/v1.5.2.7/hydranoid-haos.webp) | ![Skyress Subterra](docs/images/v1.5.2.7/skyress-subterra.webp) | ![Tigrerra Pyrus](docs/images/v1.5.2.7/tigrerra-pyrus.webp) |

| Tentaclear Darkus |
| --- |
| ![Tentaclear Darkus](docs/images/v1.5.2.7/tentaclear-darkus.webp) |

#### v1.5.2.5

- **Resolução interna nativa (720p / 1080p / 1440p / 4K).** Substitui o FSR 1.0 por renderização interna real em D3D12 (1080p por padrão), com AMD FSR 3.1 Frame Generation (até 60 FPS) disponível em todas as resoluções e SMAA aplicado apenas à cena 3D antes do HUD e textos.
- **Pacote de Texturas HD 2.0 (opcional).** Refeito para renderização interna em 4K: 76 texturas BC7 DDS com todas as fontes principais, retratos de personagens, menus, molduras do HUD e fundos 2D em 4K.
- **Correções de tela, áudio e launcher.** A tela cheia mantém 16:9 sem esticar via HDMI, o WASAPI acompanha automaticamente trocas/desconexões de fones ou saída de áudio, os filtros gráficos (`Vivid`/`Anime`, LOD bias, anisotrópico) funcionam corretamente e o launcher escala bem em telas 4K com alto DPI.

#### v1.5.2

- **NTSC-U `BLUS30356`.** O instalador e o launcher aceitam o disco americano e iniciam o executável correspondente; `BLES00758` (PAL) continua funcionando normalmente.
- **Gráficos no launcher.** Modo de exibição, SMAA, anisotropia, LOD bias e perfil de cor são salvos no `player.ini` e aparecem no RecompLauncher.
- **Perfis de controle e launcher.** Mapeamentos e ícones por dispositivo para controles PlayStation, Xbox, Nintendo e genéricos, com keymap v3 e visual renovado.
- **Menu de pausa.** `Start` abre e fecha o menu com a inclinação Sixaxis ativa.
- **Pacote HD opcional.** Cenários, HUD e efeitos são baixados do repositório de mods, verificados via SHA-256 e salvos no perfil.
- **Recomp Store.** Easy Setup, suporte ao AppImage de Linux e o mesmo manifesto no ZIP e no AppImage.

### Teclado e mouse nativos

**Onde:** `BakuganLauncher.exe` → **Usar teclado e mouse como controle** (desativado por padrão; salvo como `[Input] PcControls=1` no `player.ini`).

Não é um simples remapeamento de teclas para botões. O port reutiliza a rota de ponteiro do modo Wii do próprio jogo (`CHidManagerWii::SetPointerEnabled`, `CPointerDraw`, `GetPointerPixelXY`), publicando o mouse como ponteiro P1 nativo: passar o cursor seleciona o Bakugan em listas e na bandeja 3D, o clique confirma, e o destaque da arena e o Shooting Battle funcionam como no Wii Remote. Em combate, o movimento do mouse também controla o analógico esquerdo e o Sixaxis. O mapeamento nativo é:

| Entrada | Ação |
| --- | --- |
| Clique esquerdo | Cruz (confirmar, escolher, lançar) |
| Clique direito / `Esc` | Círculo (voltar) |
| Movimento do mouse | Ponteiro P1; analógico esquerdo e Sixaxis nas fases de combate |
| Agitar o mouse | Movimento Sixaxis (lançamento e minijogo de potência) |
| `WASD` / setas | Direcional (D-Pad) |
| `Espaço` | R2 (segurar para carregar, soltar para disparar) |
| `Enter` / `Backspace` | Start / Select |
| `Q` / `E` | Quadrado / Triângulo |
| `1` / `2` / `3` | L1 (anterior) / R1 (próximo) / L2 |
| Roda do mouse | L3 |

Consulte [Controles de PC e gerenciamento do cursor](docs/PC_CONTROLS.md).

### Bakugan restaurados na loja

A versão original de PS3 inclui os dados completos de Manion, Ravenoid, Warius e Terrorclaw, mas deixa a maioria das variantes desativada nas tabelas da loja. A v1.5.1 restaura essas entradas sem alterar os saves:

| Bakugan | Elementos | Preço |
| --- | --- | --- |
| **Manion** | Subterra, Aquos, Darkus, Haos, Ventus | 5.000 P |
| **Ravenoid** | Ventus, Haos, Pyrus | 5.000 P |
| **Warius** | Pyrus, Aquos, Darkus | 5.000 P |
| **Terrorclaw** | Ventus | 12.000 P |

Eles mantêm modelos, animações e áudio; as variantes de elemento reutilizam o modelo da espécie com texturas recoloridas. Saves de versões anteriores funcionam normalmente.

| Manion Subterra | Ravenoid Ventus | Warius Pyrus |
| --- | --- | --- |
| ![Manion Subterra](docs/images/v1.5.1/shop-manion-subterra.webp) | ![Ravenoid Ventus](docs/images/v1.5.1/shop-ravenoid-ventus.webp) | ![Warius Pyrus](docs/images/v1.5.1/shop-warius-pyrus.webp) |

<details>
<summary>Mais variantes da loja e Terrorclaw Ventus</summary>

| Manion Aquos | Manion Darkus | Manion Haos |
| --- | --- | --- |
| ![Manion Aquos](docs/images/v1.5.1/shop-manion-aquos.webp) | ![Manion Darkus](docs/images/v1.5.1/shop-manion-darkus.webp) | ![Manion Haos](docs/images/v1.5.1/shop-manion-haos.webp) |

| Manion Ventus | Ravenoid Haos | Ravenoid Pyrus |
| --- | --- | --- |
| ![Manion Ventus](docs/images/v1.5.1/shop-manion-ventus.webp) | ![Ravenoid Haos](docs/images/v1.5.1/shop-ravenoid-haos.webp) | ![Ravenoid Pyrus](docs/images/v1.5.1/shop-ravenoid-pyrus.webp) |

| Warius Aquos | Warius Darkus | Terrorclaw Ventus |
| --- | --- | --- |
| ![Warius Aquos](docs/images/v1.5.1/shop-warius-aquos.webp) | ![Warius Darkus](docs/images/v1.5.1/shop-warius-darkus.webp) | ![Terrorclaw Ventus](docs/images/v1.5.1/shop-terrorclaw-ventus.webp) |

</details>

### Desempenho em DirectX 12 em batalhas de 4 jogadores

Medido no benchmark de batalha 4P (`diagnostics/battle4p-bench`, mesma rota gravada, compilação Release):

| Por quadro, batalha de 4 | Antes (strips expandidos) | Agora (indexado + compacto) |
| --- | --- | --- |
| Vértices | ~392k vértices × 256 B ≈ 96 MiB | ~19,7 MiB |
| Buffer de índices | não utilizado | ~0,7 MiB |
| **Total** | **≈ 96 MiB** | **≈ 20,4 MiB (−79 %)** |

- **Desenho indexado real.** `DrawIndexedInstanced` com buffer de índices por paridade e strip-cut de 16/32 bits.
- **Staging pré-alocado.** 48 MiB de vértices e 8 MiB de índices por paridade reservados na inicialização, evitando realocações no meio do combate.
- **Constantes mais rápidas.** O bloco de constantes do vertex shader é reutilizado enquanto não muda, e `NV4097_SET_TRANSFORM_CONSTANT` é consumido em lote.
- **Biblioteca PSO persistente.** Pipelines são salvos em `shadercache/pso_v1_<adaptador>.bin`, reduzindo compilações nas sessões seguintes.
- **Apresentação assíncrona.** Swapchain de três backbuffers, thread de apresentação dedicada e fence por quadro melhoram a estabilidade do frame-time.

### Hotfix de controles

- **Sixaxis restaurado.** Corrigida a regressão que marcava a porta do controle como desconectada, restaurando a leitura dos sensores.
- **Vibração sempre ativa.** Controles compatíveis recebem 100% da intensidade solicitada pelo jogo.

### Recomp Store, segurança e documentação

- **Recomp Store.** Um manifesto `recomplauncher.json` validado permite ao RecompLauncher descobrir, instalar e atualizar o port pelo catálogo. [Página do jogo no catálogo](https://recomplauncher.com/game/bakugan-battle-brawlers-ps3-recomp).
- **Segurança do launcher.** `SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_APPLICATION_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32)` impede carregamento indevido de DLLs do diretório atual. O launcher usa runtime estático MSVC (`/MT`, CFG, ASLR, DEP, high-entropy VA).
- **Segurança do instalador.** O desinstalador bloqueia caminhos que passem por reparse points ou junctions antes de remover qualquer arquivo.

### Verificação da v1.5.2.9 no VirusTotal

Os sete arquivos registraram **0 detecções**. Compare o SHA-256 do seu download com a tabela abaixo.

| Arquivo | Tamanho | SHA-256 | VirusTotal |
| --- | ---: | --- | ---: |
| `Bakugan-Battle-Brawlers-Recomp-1.5.2.9-win64.zip` | 90.723.948 B | `e0357796a0ac72c978037d1462b14366cc2d1f4c0ef238baf6a2b272af1ae144` | [0/65](https://www.virustotal.com/gui/file/e0357796a0ac72c978037d1462b14366cc2d1f4c0ef238baf6a2b272af1ae144) |
| `Bakugan-Battle-Brawlers-Recomp-1.5.2.9-x86_64.AppImage` | 82.430.456 B | `a5233346bf52b9acf4e838ccb4ad386bf322dc875132bc1b91aef1675b0dc77e` | [0/63](https://www.virustotal.com/gui/file/a5233346bf52b9acf4e838ccb4ad386bf322dc875132bc1b91aef1675b0dc77e) |
| `BakuganRecomp.exe` | 58.603.520 B | `aa817084c943634a5807bd8eb537db4e32aab4b3f84f2737cdacdc230566eceb` | [0/68](https://www.virustotal.com/gui/file/aa817084c943634a5807bd8eb537db4e32aab4b3f84f2737cdacdc230566eceb) |
| `BakuganRecomp-US.exe` | 58.601.472 B | `9c0ab76b58bfd859c8c7588df751d2b7952c78513011e661e87c92476072c6f4` | [0/68](https://www.virustotal.com/gui/file/9c0ab76b58bfd859c8c7588df751d2b7952c78513011e661e87c92476072c6f4) |
| `BakuganLauncher.exe` | 429.056 B | `7f75c7f839e5f6357a4af25fa22c9df789c718c31345a6be956773dd699b5e2b` | [0/66](https://www.virustotal.com/gui/file/7f75c7f839e5f6357a4af25fa22c9df789c718c31345a6be956773dd699b5e2b) |
| `BakuganSetup.exe` | 73.728 B | `e13cf3be145b2aace46a7476b7000fe800590ff4ffffff221fef162fe97d910d` | [0/69](https://www.virustotal.com/gui/file/e13cf3be145b2aace46a7476b7000fe800590ff4ffffff221fef162fe97d910d) |
| `Uninstall.exe` | 34.816 B | `bfdae82f67356e2f5e3cbbf40d280476dc0daccf3a95479398b721bd08a55837` | [0/69](https://www.virustotal.com/gui/file/bfdae82f67356e2f5e3cbbf40d280476dc0daccf3a95479398b721bd08a55837) |

<details>
<summary>Versão anterior (v1.5.2.7)</summary>

Todos os sete artefatos registraram **0 detecções** no VirusTotal.

| Arquivo | SHA-256 | VirusTotal |
| --- | --- | --- |
| `BakuganRecomp.exe` | `b6f083ae18161d58e4beee2313965a903c0b4796ce03407672fe24c11dea6a99` | [0/67](https://www.virustotal.com/gui/file/b6f083ae18161d58e4beee2313965a903c0b4796ce03407672fe24c11dea6a99) |
| `BakuganRecomp-US.exe` | `7eabb0f703768b323c315369b6b3dd4715cd9ae119ef435c4346b4f3e234f146` | [0/68](https://www.virustotal.com/gui/file/7eabb0f703768b323c315369b6b3dd4715cd9ae119ef435c4346b4f3e234f146) |
| `BakuganLauncher.exe` | `bdcd70ce2f48e51ab71889542888ae9f99c16ab34fff403d76ff83c1221e59a3` | [0/69](https://www.virustotal.com/gui/file/bdcd70ce2f48e51ab71889542888ae9f99c16ab34fff403d76ff83c1221e59a3) |
| `BakuganSetup.exe` | `3df6d8ba7112da565d79523fea88a566d3a76e7a4c28d824dbd69182ff765d54` | [0/69](https://www.virustotal.com/gui/file/3df6d8ba7112da565d79523fea88a566d3a76e7a4c28d824dbd69182ff765d54) |
| `Uninstall.exe` | `b318f398c7945f825e54caac0208ab8f02e8f6690e9a258e4d94d01d41e210a7` | [0/69](https://www.virustotal.com/gui/file/b318f398c7945f825e54caac0208ab8f02e8f6690e9a258e4d94d01d41e210a7) |
| `Bakugan-Battle-Brawlers-Recomp-1.5.2.7-x86_64.AppImage` | `02c7bbcbe47fba7a013798093811697b3d49fa206a7d96f4f4857252ad28a623` | [0/62](https://www.virustotal.com/gui/file/02c7bbcbe47fba7a013798093811697b3d49fa206a7d96f4f4857252ad28a623) |
| `Bakugan-Battle-Brawlers-Recomp-1.5.2.7-win64.zip` | `6036fee2f1ff536da64d7d37dac059304779c777e7638e4e2992d43ff1712ffe` | [0/67](https://www.virustotal.com/gui/file/6036fee2f1ff536da64d7d37dac059304779c777e7638e4e2992d43ff1712ffe) |

</details>

<details>
<summary>Versão anterior (v1.5.2.5)</summary>

Todos os sete artefatos registraram **0 detecções** no VirusTotal.

| Arquivo | SHA-256 | VirusTotal |
| --- | --- | --- |
| `BakuganRecomp.exe` | `f94e789653d2b4516803db2c57c3a4f44380ced0ec6582415131c6930d6e674f` | [0/68](https://www.virustotal.com/gui/file/f94e789653d2b4516803db2c57c3a4f44380ced0ec6582415131c6930d6e674f) |
| `BakuganRecomp-US.exe` | `8750d029e12c57fbae2d7c1815e84241e1c8e81d15c7aec4aac2587a1100122a` | [0/67](https://www.virustotal.com/gui/file/8750d029e12c57fbae2d7c1815e84241e1c8e81d15c7aec4aac2587a1100122a) |
| `BakuganLauncher.exe` | `3b63b24f7c5fb7bf794b65fb8f6265eadc2ac9ef756ffdbcc6daaee9bd214e51` | [0/69](https://www.virustotal.com/gui/file/3b63b24f7c5fb7bf794b65fb8f6265eadc2ac9ef756ffdbcc6daaee9bd214e51) |
| `BakuganSetup.exe` | `592255c2d765768240e58934fc6fa6c5019fe2fdc052afa76543c6d5291bf81f` | [0/69](https://www.virustotal.com/gui/file/592255c2d765768240e58934fc6fa6c5019fe2fdc052afa76543c6d5291bf81f) |
| `Uninstall.exe` | `897a61716d45c2522059c3017f33844fdcf0f15d703610b644691a83e02ea7cf` | [0/69](https://www.virustotal.com/gui/file/897a61716d45c2522059c3017f33844fdcf0f15d703610b644691a83e02ea7cf) |
| `Bakugan-Battle-Brawlers-Recomp-1.5.2.5-x86_64.AppImage` | `86bc59f4d03a809ba777e8a5b8f7c870f06a89e3bdd4be874e2e0d1161c50bd2` | [0/62](https://www.virustotal.com/gui/file/86bc59f4d03a809ba777e8a5b8f7c870f06a89e3bdd4be874e2e0d1161c50bd2) |
| `Bakugan-Battle-Brawlers-Recomp-1.5.2.5-win64.zip` | `990e2c6e760411f4b7b74cf5465168547a89d30f8fd3029f6232c8dc3fc7d170` | [0/65](https://www.virustotal.com/gui/file/990e2c6e760411f4b7b74cf5465168547a89d30f8fd3029f6232c8dc3fc7d170) |

</details>

### Desempenho D3D12 e Gráficos
- **AMD FSR 3.1 Frame Generation (Optical Flow)**: Interpolação de 30 FPS nativos para ~60 FPS apresentados em arenas compatíveis com **separação de HUD (`hudless`)**, mantendo menus, cartas e interface nítidos e sem artefatos.
- **Antialiasing SMAA e Upscaling FSR 1**: Pipeline completo com **SMAA**, **AMD FSR 1.0 (EASU + nitidez RCAS configurável)** em 720p / 1080p / 1440p / 4K e **Filtragem Anisotrópica 16x** (com proteção para texturas 2D).
- **Cache Unificado de Shaders e Otimizações de Pipeline**: Cache unificado em disco (`fp_v4` / `vs_v1`) em `%LOCALAPPDATA%\BakuganRecomp\shadercache`, buscas por tabela hash, **dirty tracking de SRVs** e **atlas de fontes persistente** nos overlays.
- **Modos de Tela e Diagnóstico**: Modos nativos `windowed`, `borderless` e `fullscreen` DXGI com proporção **16:9 exata**, alternância instantânea com **`F11`** e overlay de diagnóstico em tempo real com **`F12`**.

### Ritmo e Jogabilidade em 30 / 60 FPS
- **Correção de Quantização em 144 Hz**: Corrigida a falha que limitava o ritmo de quadros a 28.80 FPS em monitores de 144 Hz, cravando **30.00 FPS estáveis**.
- **30 FPS Nativos e Modo Opcional de 60 FPS**: Os 30 FPS nativos ficam ativos por padrão (com interpolação opcional FSR 3.1 até ~60 FPS visuais), mantendo também suporte opcional a 60 FPS nativos (`PS3_FPS_CAP=60`) com a correção do botão `Start` no **menu de pausa em batalha**.

### Áudio SPU / MultiStream / WASAPI
- **Aceleração SIMD SSSE3 (~12x)**: Kernels de áudio SPU com SSE float e acesso rápido SSSE3 ao Local Store para MultiStream.
- **Limitador Dinâmico de Picos (Soft-Knee Limiter)**: Evita clipping e distorção durante combates intensos, com limpeza de slots órfãos, de-click e amortecimento adaptativo de jitter.
- **Priorização de ACKs de SPU e Encerramento Limpo de FMV**: Evita travamentos em rajadas rápidas de disparos e encerra corretamente as threads de vídeo/áudio em FMVs e ao sair do jogo.

### Sixaxis, Launcher e Instalador
- **Sixaxis e Controles Analógicos Refinados**: Emulação Sixaxis suavizada com **filtro EMA independente de FPS**, zona morta radial 2D, suporte calibrado para giroscópio real sem inclinação dupla, **modo Híbrido** (corrija com o analógico direito mesmo inclinando o controle), perfil **Padrão** por padrão e resposta progressiva no analógico esquerdo.
- **Novo Launcher Escuro Estilo Pyrus**: Interface renovada (`BakuganLauncher.exe`) com mapa interativo do controle (`assets/launcher/Control.png`), vibração SDL3, seletor de ícones de botões (`assets/button_prompts/`), opção de **teclado e mouse** nativos, persistência fiel de `player.ini` e diálogo de confirmação ao pressionar **`Esc`** no launcher.
- **Runtime Autocontido e Instalador**: O `BakuganRecomp.exe` usa o runtime dinâmico MSVC (`/MD`) com as DLLs oficiais **assinadas pela Microsoft** incluídas (sem precisar instalar o VC++ Redistributable à parte); o `BakuganLauncher.exe` é compilado com runtime estático (`/MT`). O `BakuganSetup.exe` usa APIs nativas Win32 (`virtdisk.dll` / `IShellLinkW`), aceita imagens `.iso` e pastas `PS3_GAME`, extrai SELF nativamente em C# via `SelfExtract` (zero binários de emuladores) e preserva seus saves e `player.ini`.

---

## Requisitos do Sistema

| Componente | Requisitos Mínimos | Configuração Recomendada |
| :--- | :--- | :--- |
| **Sistema Operacional** | Windows 10 de 64 bits (Versão 1909+) ou Windows 11 | Windows 10/11 de 64 bits (atualizado) |
| **Processador (CPU)** | **x86-64 com suporte obrigatório a AVX2 e SSE4.1**<br>*(Intel Core 4ª ger. Haswell / AMD Ryzen série 1000 ou superior)* | Processador de 6 núcleos / 12 threads com AVX2<br>*(Intel Core i5-10400 / AMD Ryzen 5 3600 ou mais recente)* |
| **Memória (RAM)** | 4 GB de memória RAM | 8 GB de memória RAM ou superior |
| **Placa de Vídeo (GPU)** | Compatível com Direct3D 12 Feature Level 11_0<br>*(NVIDIA GeForce GTX 960 / AMD Radeon RX 460 / Intel Iris Xe)* | Compatível com Direct3D 12 Feature Level 12_0 (para FSR 3.1 Frame Generation)<br>*(NVIDIA GeForce RTX 2060/3050 / AMD Radeon RX 6600 ou melhor)* |
| **Armazenamento** | 6 GB de espaço disponível (compatível com HDD) | 6 GB de espaço disponível em SSD |
| **Som** | Dispositivo de áudio compatível com Windows / WASAPI | Fones de ouvido ou alto-falantes estéreo / multicanal |
| **Dependências de Runtime** | **Nenhuma** (DLLs `/MD` assinadas pela Microsoft incluídas; não requer VC++ Redistributable) | — |
| **Cópia do Jogo** | Cópia legal do disco original de PS3 (PAL `BLES00758` ou NTSC-U `BLUS30356`) | Imagem `.iso` ou pasta `PS3_GAME` extraída |

> [!NOTE]
> Os binários Release são compilados com **SSE4.1** e **AVX2** ativados para os kernels SPU de áudio e computação. Processadores sem suporte a AVX2 ou SSE4.1 não são compatíveis com os binários pré-compilados.

---

## Requisito de Edição do Jogo (PAL e NTSC-U)

> [!IMPORTANT]
> Esta recompilação é compatível com a **versão PAL em disco (`BLES00758`)** e a **versão NTSC-U em disco (`BLUS30356`)** de Bakugan: Battle Brawlers.
> Ambos os discos saem do mesmo pacote; o instalador detecta o código em `PARAM.SFO` e instala o executável correspondente. O disco NTSC-U inclui áudio e textos apenas em inglês e francês (com suporte ao mod de tradução `pt-br` v1.3).

Você deve fornecer sua própria cópia legal do disco em formato **arquivo ISO (`.iso`)** ou uma pasta extraída contendo `PS3_GAME/USRDIR/EBOOT.BIN`.

---

## Instalação e Como Jogar

### Nova Instalação
1. Baixe o pacote completo **`Bakugan-Battle-Brawlers-Recomp-1.5.3.4-win64.zip`** na página de [lançamento no GitHub](https://github.com/Mauryln/Bakugan-Battle-Brawlers-PS3-recomp/releases/tag/v1.5.3.3).
2. Extraia todo o arquivo ZIP na pasta de sua preferência (mantenha `payload` junto ao `BakuganSetup.exe`).
3. Execute **`BakuganSetup.exe`** a partir da pasta extraída.
4. Selecione seu **arquivo ISO PAL (`BLES00758`)** ou **ISO NTSC-U (`BLUS30356`)**, ou a pasta **`PS3_GAME`** extraída (usando **ISO...** ou **Pasta...**).
5. Escolha a pasta de destino e os atalhos (Área de Trabalho / Menu Iniciar) e clique em **Instalar / Atualizar**. O `BakuganSetup.exe` copia os dados do jogo e extrai o `EBOOT.elf` nativamente com `SelfExtract` (sem binários de emulador).
6. Abra o jogo pelo atalho ou executando **`BakuganLauncher.exe`**, ajuste gráficos e controles e clique em **Jogar**.

### Atualizar de uma Versão Anterior
1. Feche o jogo e o `BakuganLauncher.exe`.
2. Extraia o ZIP e execute **`BakuganSetup.exe`**.
3. Selecione a pasta onde o jogo já está instalado e **deixe o campo de ISO/pasta em branco**. O instalador atualizará os binários e recursos do launcher reutilizando os dados do jogo e mantendo seus saves e `player.ini`.

### Linux (AppImage)
- **Requisitos do sistema**: `umu-launcher` (`umu-run`), `zenity`, `7zip` (`7z`) e uma GPU compatível com Vulkan 1.3 (para `vkd3d-proton` / Direct3D 12).
- **Instalação e execução**:
  ```bash
  chmod +x Bakugan-Battle-Brawlers-Recomp-1.5.3.4-x86_64.AppImage
  ./Bakugan-Battle-Brawlers-Recomp-1.5.3.4-x86_64.AppImage
  ```
- O Setup descriptografa o `EBOOT.BIN` com o mesmo material de chaves do instalador de Windows; não é necessário um dump previamente descriptografado.
- Na primeira execução ele solicita seu arquivo `.iso` ou pasta `PS3_GAME` (`BLES00758` PAL ou `BLUS30356` NTSC-U), permite escolher a versão do Proton (`GE-Proton` via `umu-run` por padrão, `UMU-Proton` ou qualquer Proton local do Steam/personalizado salvo em `~/.local/share/BakuganRecomp/linux_proton.conf`), salva dados, prefixo e saves em `~/.local/share/BakuganRecomp/` e cria os atalhos (pulados automaticamente no Gear Lever ou AppImageLauncher para evitar duplicatas). Flags opcionais: `--play` (iniciar direto), `--proton` / ação **"Select Proton Version"** (trocar Proton; `PROTONPATH=...` tem prioridade), `--setup` (reabrir o assistente) e `--check` (exibir caminhos e estado da instalação). Execute com `--help` para ver a lista completa.
- **SHA-256 (`Bakugan-Battle-Brawlers-Recomp-1.5.3.4-x86_64.AppImage`)**: `e7eee05eb51082f51951b8353d2d9260523305373efebc246d8e370bd6a09eb2`

---

## Controles e Sixaxis

A ponte de entrada suporta até **7 portas simultâneas** combinando Teclado, Mouse e Controles (DualShock 4, DualSense, Nintendo Switch Pro, Xbox/XInput e controles genéricos SDL3). O mapa editável pode ser reconfigurado no **`BakuganLauncher.exe`**; o esquema nativo de PC usa os controles fixos de [Teclado e mouse nativos](#teclado-e-mouse-nativos).

### Teclado e mouse

Ative **Usar teclado e mouse como controle** para usar ambos no jogo e na tela de seleção de saves. Com a opção desativada, o jogo usa controles físicos. F11, F12 e Alt+F4 continuam disponíveis.

### Implementação do Sensor Sixaxis

Três métodos de controle funcionam simultaneamente e podem ser ajustados no `BakuganLauncher.exe` (com o perfil **Padrão** ativo por padrão):

- **Direção com Mouse**: Inclinação natural com suavização EMA independente de FPS, zona morta radial e retorno elástico ao centro. A captura do cursor se adapta automaticamente a menus, overlays e Alt-Tab.
- **Analógico Direito**: Controle suave em 360° em controles padrão, acompanhado de mira progressiva no analógico esquerdo.
- **Giroscópio Físico e Modo Híbrido**: Suporte calibrado de sensores via SDL3 no DualShock 4, DualSense e Switch Pro sem inclinação dupla. No modo **Híbrido**, você pode corrigir a trajetória com o analógico direito mesmo com o controle inclinado.

---

## Detalhes Técnicos

- **Recompilação Estática AOT**: 15.682 funções de PPU e 1.331 de SPU compiladas para código de máquina x64 nativo com LLVM `clang-cl` `/O2`; o jogo usa o CRT dinâmico (`/MD`) com DLLs oficiais assinadas pela Microsoft, e o launcher é autocontido (`/MT`). Nenhum emulador de PS3 é distribuído ou executado.
- **Rotas SPU Aceleradas por SIMD**: Helpers SPU com SSE4.1 / AVX2 e kernels de áudio MultiStream com SSSE3 e SSE float.
- **HLE Direct3D 12**: Tradutor de command buffers RSX com envio paralelo de vértices, dirty tracking de SRVs, cache unificado de shaders em disco (`fp_v4`/`vs_v1`), SMAA, AMD FSR 1.0 e AMD FSR 3.1 Frame Generation com separação de HUD.
- **Áudio WASAPI de Baixa Latência**: Mixagem multicanal com limitador dinâmico soft-knee, amortecimento adaptativo de jitter e priorização de ACKs SPU.
- **Local dos Saves e Configurações**: Saves em `%LOCALAPPDATA%\BakuganRecomp\dev_hdd0\home\00000001\savedata`; configurações em `%LOCALAPPDATA%\BakuganRecomp\player.ini`.

---

## Agradecimentos e Créditos

Este port não seria possível sem a comunidade de emulação e recompilação de código aberto:

- **Equipe PS3Recomp e Ned Heller ([sp00nznet](https://github.com/sp00nznet))**:\
  Nosso mais sincero agradecimento aos criadores do projeto de recompilação estática **[PS3Recomp](https://github.com/sp00nznet/ps3recomp)**. Seu trabalho pioneiro na tradução PPU/SPU e na arquitetura do runtime HLE tornou este projeto possível.
- **Desenvolvedores do RPCS3 ([RPCS3](https://github.com/rpcs3/rpcs3) / [rpcs3.net](https://rpcs3.net))**:\
  Pelo emulador de PS3 e pela documentação de engenharia reversa do Cell Broadband Engine, RSX e software de sistema do PlayStation 3.
- **libsdl-org ([SDL3](https://github.com/libsdl-org/SDL))**:  
  Pelo suporte multiplataforma de detecção de controles, vibração e leitura de sensores de movimento.
- **AMD FidelityFX**:  
  Pelo FSR 1.0 (EASU + RCAS) e FSR 3.1 Frame Generation (Optical Flow).

---

## Aviso Legal e Responsabilidade

Bakugan: Battle Brawlers é © da Activision, Nowpro, Nelvana, Spin Master e Sega Sammy.  
Este projeto é uma recriação independente de código aberto e **não é afiliado, endossado nem patrocinado pela Sony Interactive Entertainment, Activision ou detentores dos direitos**.

**NÃO SÃO DISTRIBUÍDOS ARQUIVOS PROTEGIDOS POR DIREITOS AUTORAIS, CÓDIGO PROPRIETÁRIO, CHAVES OU DADOS DO JOGO.**  
Os usuários devem possuir e fornecer sua própria cópia original do disco de PlayStation 3 (`BLES00758` PAL ou `BLUS30356` NTSC-U).
