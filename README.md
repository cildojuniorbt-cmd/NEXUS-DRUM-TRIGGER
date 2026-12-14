# Nexus MDK1 · Hybrid Drum Module

App de bateria para uso ao vivo (Nexus Works Digital). A partir da versão 0.5.0 a interface é o **Nexus MDK1**:
moldura de módulo com fita de LED (cor e efeito no Setup), feita para mouse e toque (sliders e chaves, sem botões giratórios).

- **Modo HX** (acústico + trigger): trigger no bumbo + microfone (condensador ou dinâmico), estéreo virtual, bypass, som por peça.
- **Módulo** (bateria eletrônica): 16 canais, uma peça por entrada, chimbal e pratos por pads ou por overheads.
- **Mixer**: mesa analógica com display de EQ, compressor e efeitos do canal escolhido (segue o modo ativo).
- **Setup**: áudio (interface e entradas), MAP · MIDI, LED e cores, sistema (atualizações e sons).

## Abas
- **Trigger** (2 canais) – Entrada 1 e 2 disparam 2 pads. Cada pad escolhe a saída: mix estéreo, somente L ou somente R (para separar na mesa).
- **Bateria eletrônica** (até 8 canais) – 8 pads (bumbo, caixa, chimbal, tom 1, tom 2, surdo, prato 1 e 2), cada um ligado a uma entrada da
  interface e, se quiser, a uma saída própria (até 8) para gravar as peças separadas. Anti-vazamento entre as entradas.
- **EAD · Acústico + Eletrônico** – os 2 microfones formam um par estéreo. O app reconhece cada peça (bumbo, caixa, chimbal, tom 1, tom 2, prato)
  pela "impressão digital" do espectro e funciona com 2 peças juntas. **Calibrar** ensina ao app o som da sua bateria (8 batidas por peça).
  Botão **Acústico↔Kit** mistura o som real com o kit; kits prontos já mixados (EQ, compressor, reverb); **Anti-retorno** (experimental)
  tira dos microfones o som que o app toca nas caixas.
  **Trigger no bumbo** (como o Yamaha EAD10): ligue um trigger no bumbo numa entrada e o microfone em outra. O bumbo
  dispara só pelo trigger (com a força da batida) e o microfone fica só para o som acústico; o sinal do trigger nunca vai
  para o som. Com 2 entradas o microfone é mono; com 3 ou mais, as entradas livres viram o par estéreo. Opção
  **Outras peças pelo microfone**: caixa, chimbal, tons e prato também disparam pelo reconhecimento do espectro.
- **Áudio** – interface, canais (até 8 entradas e 8 saídas), taxa e buffer (use 64–128 amostras).
- **Aparência** – cores e fundo.

**Aprender**: aperte o botão e bata na peça — o app seleciona o pad (ou a peça do EAD) correspondente. **Hold**: tempo de leitura do pico de cada batida (mais tempo = força mais precisa, com um pouco mais de atraso).

Biblioteca de sons: botão **Importar sons (WAV)** (WAV, AIFF, FLAC). Kits: "Salvar kit" / "Abrir kit" (.ndtkit). A última sessão é restaurada.

## Compilar
Precisa de CMake 3.22+ e um compilador C++17. O JUCE 8 é baixado automaticamente.

    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --config Release
    ctest --test-dir build -C Release   # testes do núcleo de áudio

No GitHub, o workflow `Build` gera o app do Windows em Actions > Artifacts.
Sem placa de som/ASIO SDK o JUCE usa WASAPI no Windows; para ASIO defina `JUCE_ASIO=1` e informe o caminho do SDK da Steinberg.

## Estrutura
- `core/` – motor de áudio sem dependências (detector de batida, sons sintetizados, EQ, compressor, reverb)
- `app/` – interface JUCE
- `tests/` – testes automáticos do núcleo


## v0.4.2
- **Mixer**: fader de volume, pan, mudo (M) e solo (S) por peça (Bateria eletrônica ou EAD), canal dos microfones e volume geral, com medidores.
- **Efeitos**: reverb, equalizador de 3 bandas, compressor e eco (delay) no mix principal, e **efeitos por peça**: envio de reverb, envio de eco e EQ próprio para cada peça (ex.: mais reverb só na caixa).
- **MIDI**: entrada (módulo/teclado dispara os pads), saída (cada batida envia uma nota), notas editáveis por peça com "Aprender".

## Instalação
- **Windows:** baixe `NexusMDK1-Setup.exe` na página de Releases e execute. Ele cria atalhos no Menu Iniciar (e na área de trabalho, se quiser) e pode ser desinstalado em Configurações › Aplicativos.
- **Mac:** abra `NexusMDK1-macOS.dmg` e arraste o app para **Aplicativos**. Na primeira vez, clique com o botão direito no app e escolha **Abrir**.

## v0.4.3 · Sons acústicos gravados
- 16 sons de bateria acústica gravada (bumbo 24", caixa 14" com rimshot e aro lateral, chimbal fechado/meio-aberto/aberto/pedal, 4 tons, ataque, condução, cúpula e china), cada um com **várias camadas de força** e **variações** que se alternam (sem efeito "metralhadora"), em estéreo.
- Kits prontos novos: Acústico Nexus, Rock de Arena, Estúdio Seco e Sala Grande (os eletrônicos continuam).
- **Kits Nexus 1 a 12** + surdos de marcação: 133 sons de replace/samples de bateria brasileira (sertanejo, forró, piseiro, gospel…), autorizados pelos autores. Os kits ficam em `sounds/nexus/sons.json` e aparecem no seletor de kits.
- Origem dos sons: *Big Rusty Drums*, Karoryfer Samples, licença CC0 1.0 (domínio público). Veja `sounds/rusty/CREDITOS.txt`.

## v0.4.4 · Trigger no bumbo no EAD
- Novo modo da aba EAD igual ao Yamaha EAD10: bumbo por trigger físico + microfone só para o som (veja a aba EAD).
- **Tipo de microfone**: Condensador (som natural; ligue o phantom 48V) ou Dinâmico (o app aplica pré de +12 dB e um pouco de brilho). Botão **Ganho mic** para ajuste fino.
- **Atualizações**: botão no topo (ao lado da engrenagem) que consulta o GitHub. Com versão nova, ele acende e abre a página de download. O app também verifica sozinho ao abrir.
- **Bypass**: chave que deixa sair só o som acústico do microfone (sem sons do kit e sem efeitos), para comparar ou como emergência no palco.
- **Estéreo virtual**: com 1 microfone, o som acústico sai em estéreo (médios e agudos espalhados, grave no centro; somando E+D volta o original). A **Largura** controla a abertura.

## v0.5.0 · Nexus MDK1
- Interface nova inteira (Modo HX, Módulo, Mixer e Setup), escalável para qualquer tamanho de tela.
- Módulo com 16 canais e modo Overhead (chimbal e pratos pelo som real de 2 microfones).
- Fita de LED com 8 cores e efeitos (fixo, respirar, batida, arco-íris); a tela acompanha a cor.
- Fonte Rajdhani (SIL Open Font License, veja `assets/ui/OFL-Rajdhani.txt`).


## ASIO

No Windows, o app suporta drivers ASIO. O ASIO SDK da Steinberg é baixado durante a compilação (CI) e não faz parte deste repositório. ASIO é marca registrada e tecnologia da Steinberg Media Technologies GmbH.
