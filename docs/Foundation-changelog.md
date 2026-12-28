# Alterações experimentais do Foundation

Comparação com 5a53717d, somente Switch original.

- **B1 e B2** — descoberta em HTTPS pareado, nome por sessão, mudança manual de bitrate e contagem de bytes de vídeo. B2 aceita também pareamentos antigos sem chave pública salva.
- **B3** — controle adaptativo opcional no cliente, negociação de FEC pelo SDP, resumo de perdas na fila RTP e diagnósticos. Teste de perda artificial separado da compilação normal.
- **B4** — experimento de reconfiguração ao vivo retirado após PANIC. Não distribuído no pacote.
- **B5 e B6** — alternância de perfil com reconexão, reinício dos contadores de rede e seleção de monitores por aplicativo iniciado ou retomado.
- **B7 a B9** — entrada TRRS sob demanda, envio Opus nativo criptografado, Precision Touchpad e confirmação de Super Commands. Scripts de compilação isolada e testes.
- **B10** — indicação MIC, encerramento de captura em falhas de conexão, atualização do menu após reconexão e empacotamento dos shaders versionados.
- **B11** — dimensões físicas no viewport do Deko3D para corrigir o enquadramento no dock. O vídeo e a interface passam a preencher a TV. Requer nova medição do custo de pós-processamento.
- **B12** — log de negociação e envio do microfone, estado de captura e contador de pacotes na telemetria. Nenhuma alteração na seleção do dispositivo no Windows.
- **B13** — amostragem de memória do alocador e do processo no painel detalhado, com intervalo de cinco segundos.
- **B14** — validação das respostas de bitrate e Super Commands com o mesmo leitor XML. Liberação da lista parcial de aplicativos e comandos quando há erro de leitura.
- **B15** — preservação da escolha de monitor durante a consulta de servidor que precede a conexão. O modo de vídeo também segue na retomada de hosts Foundation que anunciam suporte a monitor virtual sem o endpoint de bitrate.
- **B16** — espera de 550 ms em trocas de perfil do Foundation com gerenciamento de monitores para dar tempo à liberação da sessão anterior. A espera é cancelável e não bloqueia o desenho. A mudança de bitrate continua sem espera ou reconexão.
- **B17** — o microfone exige uma seção de áudio ativa que anuncie o formato Opus e os parâmetros esperados no mesmo payload. Ajustado o nome do touchpad no menu para caber ao lado de **Desligado**.
- **B18** — controles do Foundation em uma aba própria, construída apenas quando recebe foco. O conteúdo de **Opções** voltou a ser o do cliente original.
- **B19** — a aba **Foundation** abre primeiro quando há recursos disponíveis. As abas são criadas no menu da sessão, sem registrar funções globais com ponteiros para a transmissão. A ordem original é preservada nos demais servidores.
- **B20** — a reconexão descarta avisos e contadores antigos. O ABR e o painel recebem amostras completas com quadros recebidos e perdidos no mesmo intervalo. A taxa de entrada passa a incluir o tempo de espera entre janelas.
- **B21** — o menu da sessão mostra os valores ativos de perfis personalizados. Depois de uma alteração, **Restaurar perfil** volta aos ajustes de vídeo iniciais compatíveis, incluindo Nativa com troca automática entre portátil e dock.
- **B22** — a URL da sessão RTSP é liberada após o último uso. Uma resposta de recusa preserva o estado anterior do aplicativo e descarta o nome provisório usado no controle de bitrate. A descoberta rejeita uma máscara de codecs ausente ou inválida sem encerrar o cliente.
- **B23** — a preferência de FEC inicia em **Servidor**. A opção **Adaptativo** continua disponível nos hosts que anunciam suporte. O cliente mostra a preferência e o percentual do último bloco em linhas de diagnóstico, mantém a escolha ao alternar perfis e negocia a troca por reconexão.
- **B24** — o cliente abre o serviço de brilho sob demanda e o libera após cada uso. Evite a B23 devido a um PANIC durante um ajuste de bitrate com ABR. A causa inicial permanece em investigação.
- **B25** — **R** na lista de aplicativos testa a conexão com o Foundation antes da transmissão. Mostra download, resposta HTTPS, variação e sugestões para 720p60 e 1080p60. Nenhuma preferência é alterada.
- **B26** — faixas de ABR do Android V+ nos modos Equilibrado, Qualidade e Baixa latência. A seleção manual atualiza a base sem desligar o modo. O painel identifica o controle local ou do Foundation e a faixa ativa.
- **B27** — barra para ajustar o bitrate da sessão, com prévia da faixa do ABR, confirmação, cancelamento e atalho para recuperar o valor salvo.
- **B28** — últimos ajustes por PC e jogo em **ZR**. Aviso com opção de usar o bitrate sugerido por um teste recente apenas na sessão. A base e o modo ABR acompanham a reconexão. Perfil e aviso verificados no portátil com B35.
- **B29** — menos atualizações do ABR no teto estável, controle local quando o Foundation informa que o ABR foi desativado e percentual de dados ausentes antes da recuperação por FEC na conexão. Cadência de envio verificada no portátil com B35. Falta conferir o controle local com o ABR do servidor desativado.
- **B30** — a resolução nativa só reconecta após um segundo com a mesma dimensão válida. Os atalhos de monitor e rede dependem das capacidades atuais do PC. A lista identifica a tela principal quando informada. Lista verificada no portátil com B35. Falta repetir a troca de modo.
- **B31** — intervalos de desenho e de entrada na fila, profundidade nas repetições programadas e descartes de ressincronização no painel detalhado. Medições conferidas no portátil com B35.
- **B32** — o microfone descarta blocos captados antes de sair do mudo, reinicia o estado do Opus e mostra o pico da entrada. Validação física pendente.
- **B33** — o touchpad tenta cancelar contatos pendentes quando a fila volta a aceitar entradas. Ao reconectar, descarta o gesto anterior. Validação física pendente.
- **B34** — consulta de Super Commands ao abrir pelos Favoritos e conferência do jogo, nome e ID antes de enviar um comando confirmado. Validação física pendente.
- **B35** — recuperação dos perfis após interrupção entre gravação e troca dos arquivos, preservando cópias anteriores. Perfil salvo e reaberto no portátil. Recuperação após interrupção simulada apenas no PC. Evite esta versão após o terceiro PANIC observado durante os testes.
- **B36** — hora, rede e bateria no canto superior direito da tela principal e do menu da transmissão. Rodapé reservado aos atalhos, indicação de ZR na capa dos jogos com perfil e atualização automática da lista após encerrar um aplicativo no Foundation. O cliente envia um único pedido de encerramento. Indicadores e sete atalhos conferidos no portátil com a B37. A lista se atualizou ao encerrar o aplicativo pelo catálogo.
- **B37** — os seletores preservam só os atalhos no rodapé. O painel detalhado registra intervalos e tempo acumulado de entrada e desenho dos quadros, sem alterar a cadência. Seletor e painel conferidos no portátil. Ainda falta comparar sessões longas com os novos contadores.
- **B38** — a interface recebe o resultado da conexão na linha principal. Respostas antigas deixam de alterar o jogo e o bitrate da sessão seguinte. Tocar na tela não agenda mais temporizadores do indicador do iOS. No portátil, o OpenTaiko iniciou, reconectou e voltou ao catálogo. A causa inicial dos PANICs continua em investigação.
- **B39** — Ajuste da fila a 60 FPS no Switch 1 para reduzir repetições seguidas de descartes quando os quadros chegam perto do momento do desenho. Validação física pendente.
