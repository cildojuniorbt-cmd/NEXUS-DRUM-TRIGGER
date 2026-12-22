# Nexus MDK1 — guia para publicar nas lojas

Este guia é para a conversa que vai subir o app (Apple Developer e Google Play já logados).
Tudo o que é código e imagem já está pronto neste repositório. Falta só o que depende das contas.

- Repositório: `cildojuniorbt-cmd/NEXUS-DRUM-TRIGGER` (ramo `main`)
- Identificador do app (as duas lojas): **`com.nexusworksdigital.drumtrigger`**
- Nome: **Nexus MDK1** · Versão: **0.9.11**
- Textos, respostas dos formulários e lista de imagens: [`TEXTOS-DAS-LOJAS.md`](TEXTOS-DAS-LOJAS.md)
- Política de privacidade: https://nexusworksdigital.com.br/nexus-drum-trigger/privacidade.html
- Imagens das lojas no site: `https://nexusworksdigital.com.br/play/nexus-mdk1/…` e `…/appstore/nexus-mdk1/…`

---

## Google Play

### 1. Chave de upload (uma vez só)
O dono do app tem o arquivo **`mdk1-upload.jks`** e a senha (entregues fora do GitHub).
No GitHub, em *Settings › Secrets and variables › Actions › New repository secret*, criar:

| Segredo | Valor |
|---|---|
| `ANDROID_UPLOAD_KEYSTORE_B64` | o arquivo `mdk1-upload.jks` em base64 (vem pronto em `mdk1-upload.jks.base64.txt`) |
| `ANDROID_UPLOAD_KEYSTORE_PASS` | a senha |
| `ANDROID_UPLOAD_KEY_ALIAS` | `mdk1upload` |

Depois, em *Actions › Build › Run workflow* (ramo `main`), rodar de novo. Quando terminar, o arquivo
**`NexusMDK1-GooglePlay.aab`** fica na Release `latest` e nos artefatos da execução (`google-play-aab`).
Sem os segredos, o AAB sai com chave de teste e a Play recusa.

### 2. Play Console
1. *Criar app* → nome “Nexus MDK1 – Módulo de Bateria”, idioma Português (Brasil), App, Gratuito.
2. *Painel › Configurar o app*: preencher com as respostas de `TEXTOS-DAS-LOJAS.md` (privacidade, acesso, anúncios, classificação, público-alvo, segurança dos dados, categoria Música).
3. *Presença na loja › Página principal*: textos + ícone 512 + recurso gráfico + capturas de celular e de tablet (7" e 10" usam as mesmas `tablet-*.png`).
4. *Testes › Teste interno* (recomendado primeiro) ou *Produção* → *Criar versão* → enviar o `.aab` → aceitar a **Assinatura de apps do Google Play** → salvar → revisar → publicar.
5. Contas pessoais novas na Play costumam exigir **teste fechado com 12 testadores por 14 dias** antes de liberar Produção. Se aparecer essa exigência, criar o teste fechado com a mesma versão.

O `versionCode` sobe sozinho a cada execução (1000 + número da execução), então pode enviar versões novas sem mexer em nada.

---

## App Store (iPhone e iPad)

### 1. Registrar o app
1. https://developer.apple.com › *Identifiers*: o ID `com.nexusworksdigital.drumtrigger` é criado sozinho no primeiro envio (assinatura automática). Se preferir, crie antes como *App ID* explícito.
2. https://appstoreconnect.apple.com › *Apps › +* › *Novo app*: plataforma iOS, nome **Nexus MDK1: Módulo de Bateria**, idioma Português (Brasil), Bundle ID `com.nexusworksdigital.drumtrigger`, SKU `nexus-mdk1`.

### 2. Chave da API (uma vez só) e segredos do GitHub
1. App Store Connect › *Usuários e acesso › Integrações › Chaves da API do App Store Connect* › gerar chave com acesso **Admin** (precisa de Admin para a Apple criar os certificados sozinha). Baixar o `AuthKey_XXXX.p8` (só baixa uma vez) e anotar **Key ID** e **Issuer ID**.
2. Team ID: developer.apple.com › *Membership details*.
3. No GitHub, criar os segredos:

| Segredo | Valor |
|---|---|
| `APPLE_TEAM_ID` | Team ID (10 caracteres) |
| `ASC_KEY_ID` | Key ID |
| `ASC_ISSUER_ID` | Issuer ID |
| `ASC_KEY_P8` | conteúdo inteiro do arquivo `.p8` (com as linhas BEGIN/END) |

### 3. Enviar para o TestFlight
GitHub › *Actions › “iOS · TestFlight” › Run workflow*. Em ~15 min a compilação aparece no
App Store Connect › *TestFlight* (o processamento da Apple leva mais alguns minutos).
O número da compilação sobe sozinho (2000 + número da execução).

### 4. Publicar
1. App Store Connect › o app › *Distribuição › versão 0.9.11*: textos, palavras-chave, URLs, capturas (iPhone 6,9" e iPad 13"), “Notas para a revisão”.
2. *Privacidade do app*: “Nenhum dado coletado”. *Classificação etária*: tudo “Nenhum” (4+). Preço: Grátis.
3. Escolher a compilação do TestFlight → *Adicionar para revisão* → *Enviar*.

---

## Observações importantes
- **Celular:** o app funciona deitado (paisagem). No celular a moldura decorativa é cortada para a área útil ficar maior, mas os textos ainda ficam pequenos; um layout próprio para celular é a próxima melhoria recomendada. Tablet e iPad ficam bons.
- **Atualizações:** nas versões das lojas o botão “verificar atualizações” fica desligado (quem atualiza é a loja), como as lojas exigem.
- **Interface de áudio:** no iPhone/iPad funciona qualquer interface USB class-compliant (USB-C ou adaptador da Apple). No Android, muitos aparelhos só usam 2 entradas.
- **Compras Pro:** ainda não existem no MDK1. Se forem criadas depois, a política de privacidade já cobre (pagamento pela loja).
