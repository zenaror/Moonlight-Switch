# Moonlight V+ no Switch de primeira geração

O menu de aplicativos mostra **Moonlight V+**. O NRO e a aba **Sobre** identificam **XITRIX & zenaror**. A pasta de configurações continua sendo `Moonlight-Switch`. Preserve a pasta ao atualizar para manter os pareamentos.

**Ajuda das opções.** Selecione uma opção e pressione **X** ou toque em **Ajuda** no rodapé. Use **B** ou **Fechar** para voltar à mesma opção. O atalho acompanha a troca de botões dos menus. Consulte a indicação no rodapé em **Configurações** e, durante a transmissão, em **Opções**, **Foundation** e **Moonlight V+** ou **Ferramentas locais**.

Por exemplo, **Nitidez RCAS** realça os contornos de textos e objetos no Switch. Experimente aumentar a intensidade aos poucos. Se as bordas ganharem halos ou a imagem ficar granulada, reduza.

**Se uma gravação for interrompida.** Na B57, o cliente confere uma cópia temporária antes de substituir `settings.json`. Se o arquivo principal faltar na próxima abertura, ele prioriza a última versão confirmada. Se o arquivo existir mas estiver ilegível, o cliente o preserva e bloqueia novas gravações nessa execução. Em caso de aviso, confira o espaço livre com o app fechado e preserve a pasta inteira, inclusive `settings.json.vplus-*`. Não compartilhe esses arquivos. A recuperação depende da integridade dos dados no cartão.

**Versão experimental.** O desenvolvimento parte de XITRIX/Moonlight-Switch em `5a53717d001ef2d42b1fc67911e59cb5956e6e7e`, no fork zenaror. A branch é `dev/foundation-switch`. Não execute a B4 nem arquivos com prefixo TEST-ONLY.

Testamos o Foundation em um Switch de primeira geração, no portátil e no dock, com H.264 e HEVC. O bitrate muda durante a transmissão. Trocar FPS, resolução ou política de FEC interrompe o áudio e o vídeo. O cliente pede para retomar o mesmo jogo no PC. Os testes físicos deste marco usam o Foundation. A compatibilidade com Sunshine convencional é verificada em testes locais com respostas simuladas.

**Painel após a retomada na B73.** Ao reconectar ou voltar do repouso, o cliente inicia uma nova medição da taxa de desenho. O intervalo sem transmissão ficava misturado à primeira leitura ou o painel repetia a taxa anterior. Até chegar uma amostra de decodificação ou de desenho, o painel detalhado mostra **N/A**. A contagem de perdas por segundo recomeça ao trocar de conexão.

**Quadros e retomada na B72.** O painel conta uma imagem nova quando o cliente envia o desenho final. Se o primeiro envio falhar, o cliente ainda pode tentar a mesma imagem. Ela conta uma vez se o envio funcionar ou como um descarte se outra imagem tomar o lugar dela antes disso. A latência vai da chegada ao início do desenho aceito. O tempo até a TV exibir a imagem fica fora dessa medida.

Nas conexões com a extensão de FEC v1 do Foundation, dez segundos seguidos de desenhos recusados acionam a retomada. O limite de três tentativas é compartilhado com as falhas de rede e decodificação. A retomada depende de o aplicativo continuar respondendo. A causa da tela laranja segue em aberto.

**Proteção da imagem na B71.** Se o Deko3D não conseguir preparar a luminosidade e a cor do mesmo quadro, o cliente pula o desenho. Após uma atualização parcial, o cliente prepara as duas partes novamente. Os testes dessa falha usaram o PC com a fila gráfica simulada. A relação com a tela laranja segue sem confirmação.

**Bitrate por resolução e FPS.** Mudar a resolução, os FPS ou a escala da resolução Nativa em **Configurações** atualiza a barra automaticamente. Depois, use a barra para escolher outro valor. As setas avançam de 0,5 em 0,5 Mbps. Reabrir o menu ou escolher o mesmo modo mantém o ajuste manual.

| Resolução | 30 FPS | 40 FPS | 60 FPS |
| --- | ---: | ---: | ---: |
| 360p | 1 Mbps | 1 Mbps | 2 Mbps |
| 480p | 2 Mbps | 3 Mbps | 4 Mbps |
| 540p | 3 Mbps | 4 Mbps | 5 Mbps |
| 720p | 5 Mbps | 7 Mbps | 10 Mbps |
| 1080p | 10 Mbps | 13 Mbps | 20 Mbps |

Em Nativa, o cálculo considera a escala e o tamanho da tela. O teto de 20 Mbps vale só para a sugestão automática. A barra manual mantém o intervalo de 0,5 a 100 Mbps. Abrir o menu ou reconectar sem mudar o modo preserva o ajuste manual. Reativar um perfil salvo respeita o bitrate dele.

Durante a transmissão com Foundation, a troca de modo recalcula a taxa da sessão quando o ABR está desligado e não há bitrate manual salvo para o host. O cliente respeita o limite informado pelo PC. A base do ABR e a sugestão temporária do teste de rede ficam preservadas. As opções de resolução e FPS disponíveis durante a transmissão continuam as mesmas.

**Encerramento da conexão na B69.** O cliente preserva o aviso de desconexão se o Switch recusar a criação da tarefa que o envia. Se a sessão terminar durante a abertura, uma resposta atrasada não volta a ativá-la nem apaga o erro original. Verificações em PC com falhas simuladas. A recuperação depende de o aplicativo e o sistema continuarem respondendo.

**ABR no dock na B68.** Com HEVC em 1080p60, FEC Servidor e base de 10,1 Mbps, o alvo do Equilibrado ficou em 20,2 Mbps nas leituras ao longo de 30 min 20 s na abertura animada de um jogo. A mediana de vídeo útil foi 14,97 Mbps. Houve quatro quedas de fluidez. O teste não mede a taxa máxima em partida. A causa da tela laranja continua em aberto.

**Se o decodificador ficar sem produzir imagens.** A partir da B74, o Switch também tenta recuperar o vídeo quando chegam quadros completos com intervalos de até dez segundos e o decodificador aceita os dados sem produzir imagem. O cliente verifica a saída a cada entrega. Se a espera atingir cinco segundos, pede um quadro de referência. Se atingir dez segundos, solicita uma retomada. Uma imagem válida tem prioridade, mesmo no limite do prazo. Ao voltar do repouso ou do menu HOME, o prazo recomeça.

Na B75, se o aplicativo continua desenhando enquanto o decodificador fica sem produzir imagens, a espera também conta quando o intervalo entre duas entregas ultrapassa dez segundos. O pedido só ocorre ao terminar uma entrega sem imagem. Uma pausa longa no desenho ou uma mudança de foco interrompe essa verificação adicional.

A recuperação exige a extensão de FEC v1 do Foundation e um decodificador que continue respondendo. O teste de entregas espaçadas simulou as respostas do decodificador no PC. A causa da tela laranja continua em aberto.

**Se a conexão mudar com o menu aberto.** As seleções da aba Foundation feitas na conexão anterior são descartadas. Reabra a aba para conferir as opções da nova conexão. Os botões de desconectar e encerrar continuam no menu.

**Recuperação do áudio na B67.** Quando a rede entrega pacotes fora de ordem, o receptor considera a duração do bloco de áudio e a margem de 10 ms para a correção de perdas. Quando chega o pacote que faltava, o cliente libera na mesma leitura os seguintes que já estiverem em ordem. Pacotes recebidos na ordem seguem direto para o decodificador. Uma falha de bloco no painel indica que a fila desistiu da recuperação. O contador por si só não mede cortes audíveis.

**Se o vídeo parar na B66.** Depois da primeira imagem, a sessão com Foundation e FEC v1 verifica se os quadros continuam chegando completos. Pacotes soltos não bastam para reiniciar a contagem. Após cerca de cinco segundos sem progresso, o cliente pede um quadro de referência. Se o vídeo voltar, o jogo continua. Se a espera chegar a dez segundos, o cliente tenta retomar o mesmo jogo. Uma imagem estática transmitida normalmente mantém a conexão. O console e o aplicativo precisam estar respondendo.

**ABR Equilibrado na B64.** No dock, em um menu animado a 1080p60 com HEVC e FEC do servidor, o alvo ficou em 20,2 Mbps durante 15 minutos. A taxa de vídeo útil foi menor e houve duas quedas breves de fluidez. O teste não determina o limite em partida nem explica a tela laranja da B61.

**Teste da B64 no dock.** Uma cópia de teste simulou a interrupção da leitura dos pacotes de vídeo durante uma transmissão HEVC em 1080p60. O áudio continuou chegando. O receptor pediu um quadro completo e, como o vídeo continuou indisponível, o cliente retomou a transmissão na primeira tentativa. A versão normal, sem simulação, retomou o mesmo jogo pelo catálogo e o encerrou pelo menu. A recuperação de um travamento do sistema continua sem confirmação.

**B63 no dock.** Com HEVC 1080p60 e FEC do servidor, o ABR do Foundation chegou ao teto dos perfis Baixa latência e Qualidade. No perfil Qualidade, o alvo se manteve em 15,1 Mbps por 15 minutos. Desligar o ABR restaurou a base. Também foi possível desconectar pelo menu e retomar o mesmo jogo. Esses resultados se limitam à cena e à rede testadas.

**Recuperação automática.** Durante uma transmissão real, uma cópia de teste da B63 simulou uma falha no receptor de vídeo. O cliente retomou o jogo automaticamente na primeira tentativa e voltou a receber áudio. A simulação ficou fora do NRO de distribuição. A interrupção da B61 e a tela laranja continuam sem causa confirmada.

**O que foi verificado na B61.** No portátil, desconectar pelo menu manteve o jogo aberto no PC. O cliente retomou a transmissão e encerrou o jogo pelo menu. Em outra sessão com HEVC por hardware, a versão de distribuição completou 30 minutos com bitrate fixo em 720p60 no portátil e 30 minutos em 1080p60 no dock. Ao encaixar o Switch, o cliente reconectou e retomou o mesmo jogo automaticamente. A fluidez oscilou. Durante um teste posterior com o ABR Equilibrado, o áudio e o vídeo pararam no dock. Em seguida, a tela ficou laranja. Mantenha o ABR desligado e evite repetir a subida do bitrate. A causa e o limite sustentável continuam em aberto. A recuperação após travamento ainda não foi confirmada.

**Painel de transmissão desde a B62.** O valor seguido de **target** é o alvo solicitado. Confira o vídeo útil em **Frame data**, a entrada do decodificador em **Decoder input** e os quadros novos em **shown**. As taxas de vídeo ficam em **N/A** se a respectiva medição passar mais de dois segundos sem atualização. A latência até o desenho também fica em **N/A** nos intervalos sem amostras. A tela pode atualizar 60 vezes por segundo repetindo a última imagem. Na B63, o painel detalhado foi conferido durante a transmissão no dock. A indicação de dados vencidos foi testada em simulação no PC.

**Aviso de estabilidade.** Evite as versões B4, B23 e B35. Houve três PANICs durante os testes. Os relatórios registram uma falha do serviço de exibição de erros. A causa inicial permanece desconhecida. A troca de resolução ao vivo foi removida e o cliente só abre o serviço de brilho ao consultar ou ajustar a tela.

**Evite também as versões B38 a B41.** Na B41, a consulta ao PC expirou ao voltar ao catálogo e o cliente fechou ao guardar a mensagem de erro. A B42 restabelece as opções do SDK que permitem acessar os dados de cada tarefa no Switch. A falha da B39 ao usar o teclado virtual continua em aberto.

**Evite a B45 e a B45a.** Houve um travamento com tela laranja durante os testes da B45. A B45a tem o mesmo executável. A causa permanece desconhecida.

**Reconexão.** Na B50, um indicador de espera substitui os dados da transmissão anterior. Se a tentativa falhar, o cliente informa quando o pedido excedeu o tempo de espera. Confira se o jogo continua aberto no PC e tente novamente pela lista. O cliente não relança o jogo por conta própria.

**Confirmação do Foundation.** A B60 exige confirmação ao iniciar, retomar ou encerrar um jogo. Se a resposta chegar vazia ou contraditória, atualize a lista com **X** para verificar o estado do jogo antes de tentar novamente. Se um atalho retomar outro jogo que já estava aberto, o cliente mantém o identificador desse jogo. No Switch 1 portátil, a B60 abriu o jogo, desconectou sem fechá-lo, retomou a transmissão em 720p60 e encerrou o jogo pelo menu. As respostas inválidas foram simuladas no PC.

**Quedas em sequência.** Na B56, se a conexão volta mas o vídeo continua falhando, o Switch faz até três retomadas automáticas. Se a falha persistir, ele para a transmissão e mostra um aviso. Feche o aviso para voltar à lista. O jogo no PC não recebe uma ordem de encerramento. O contador zera quando o cliente envia para desenho, na mesma conexão, o equivalente a um segundo de quadros novos, por exemplo, 60 quadros a 60 FPS. A troca de perfil ou FEC, a preparação do microfone e o repouso também zeram o contador. Uma falha no próprio pedido de retomada continua sendo informada de imediato.

**Interrupção com o menu aberto.** A partir da B55, se a sessão terminar com uma janela de ajuste sobre o menu, o cliente fecha as janelas em ordem e descarta a prévia pendente. Se aparecer um aviso de erro, feche-o para voltar à lista. Essa saída não pede para encerrar o jogo no PC.

**Volta à lista de jogos.** A partir da B51, se a consulta do host ou do catálogo exceder o tempo limite, o cliente espera meio segundo e tenta atualizar a lista uma vez. Isso vale para uma lista do Foundation já carregada, com o mesmo PC pareado e endereço. Se a espera se repetir, feche o aviso e confira o estado do jogo antes de escolher a próxima ação. A atualização do catálogo nunca repete um pedido de abrir, retomar ou encerrar o jogo.

Se ocorrer um PANIC, anote a versão do NRO, o horário, a última ação e a última resposta visível. Após reiniciar, preserve os arquivos novos em `atmosphere/fatal_errors`, `atmosphere/fatal_reports` e `atmosphere/crash_reports`, se houver. **Mostrar logs** exibe eventos na tela do Switch 1. Eles se perdem ao fechar o cliente. Mantenha os relatórios brutos, as configurações e os dados de pareamento em privado.

## Instalação e uso

1. Preserve seu NRO anterior, configurações e pareamentos. Descompacte o pacote na raiz do cartão, mantendo a pasta separada `switch/Moonlight-Foundation/`. A configuração existente pode ser compartilhada. Execute no modo aplicativo. Para voltar, abra o NRO anterior e restaure os ajustes anotados.
2. Selecione o host pareado. Comece em 1280×720 a 60 FPS no portátil ou 1920×1080 a 60 FPS no dock, com aceleração H.264 ou HEVC e clocks de fábrica. Use a configuração normal para personalizar o perfil. Em resolução Nativa o mecanismo original segue as dimensões da tela após estabilização por um segundo e reconecta.
3. Na lista de aplicativos, pressione **L** para consultar monitores quando disponível. Escolha o padrão do servidor, um dispositivo listado ou o virtual anunciado como pronto. O monitor principal recebe uma indicação quando o servidor fornece essa informação. A escolha vale para o próximo início ou retomada e para as reconexões durante a sessão. Atualizar a lista redefine a escolha. A resolução e a frequência solicitadas seguem o perfil de vídeo. O host decide o modo aplicado. No Windows 11, confira **Sistema → Tela → Exibição avançada**, selecione a tela para consultar e leia o modo de sinal ativo.
4. Abra o menu da sessão com **− e +**. A primeira aba é **Opções**. Em uma sessão compatível, seguem **Foundation**, **Moonlight V+** e **Deslogar**. Em outros servidores, você verá **Opções**, **Ferramentas locais** e **Deslogar**. Em **Foundation**, escolha **Bitrate alvo** para mudar o valor sem reiniciar o jogo. Em **Bitrate adaptativo**, selecione o modo pelo nome. O padrão é **Desligado**. O PC pode limitar o total e reservar parte para áudio, correção de perdas e outros dados. Uma cena simples pode exigir bem menos vídeo.
5. **FPS** e **Resolução** permitem escolher 30 ou 60 FPS e 720p ou 1080p. A transmissão reconecta com o jogo aberto. O Switch salva as escolhas confirmadas para este host. Selecionar a mesma resolução fixa esse tamanho sem reconectar, inclusive ao passar para o dock. **Restaurar perfil** remove as duas preferências e recupera os valores globais ou do perfil aberto com **ZR**. Em Nativa, o cliente volta a acompanhar a tela após um segundo de tamanho estável. A restauração requer um perfil de até 1080p60 ou Nativa até 1× e 60 FPS. O microfone volta desligado. O touchpad volta se estiver selecionado e disponível.
6. Em **Opções → Estatísticas da transmissão → Detalhadas**, compare recebidos, decodificados, renderizados, apresentados pelo relógio local, quadros pulados e lacunas à entrada do decodificador. Compare **Frame data** com **Decoder input** para distinguir o vídeo remontado da entrada do decodificador. RTT e variação dependem do transporte. FEC mostra o parâmetro de paridade informado no último bloco de vídeo e a contagem de pacotes de dados ausentes antes da correção na última janela. O parâmetro de paridade pode ultrapassar 100% em blocos pequenos quando o servidor impõe um mínimo de pacotes de correção. A fração de pacotes ausentes indica a perda antes da recuperação. A latência até o desenho não mede o atraso até os fótons da tela. A partir da B31, o painel mede o intervalo entre desenhos (Draw) e entre entradas de quadros decodificados na fila (Push). Mostra o percentil 95 arredondado para cima em ms, o máximo e quantas vezes a cadência repetiu um quadro em cada profundidade de fila. O contador após ABR indica coincidência temporal. Essas medições recomeçam ao abrir as estatísticas detalhadas ou reconectar. Na B37, **Intervals** mostra contagem e duração acumuladas para Draw e Push. Para medir a taxa em um trecho, divida a diferença de contagem pela diferença de segundos entre duas leituras da mesma sessão.
7. **Microfone TRRS** exige suporte SDP do Foundation, entrada habilitada no PC e headset com microfone conectado ao conector de 3,5 mm. Escolha Preparar, aguarde reconectar e reabra a aba **Foundation**. A preparação mantém a captura desligada. Transmitir inicia captura e envio. Silenciado interrompe o envio sem fechar o dispositivo. Desligado encerra a captura. No Windows, abra `mmsys.cpl` e confira a barra da entrada na aba **Gravação**. Com o destino VB-CABLE, observe **CABLE Output**. No modo automático, o Foundation pode usar **Sunshine Virtual Microphone**. O Moonlight mantém o dispositivo padrão escolhido no Windows. Não há gravação local. O adaptador recusa listas ambíguas, entradas diferentes de BuiltInHeadset ou formato diferente de PCM16 estéreo a 48 kHz. A identificação da rota não comprova que o plugue esteja inserido. Sem Bluetooth ou USB. Desde a B32, reativar o envio descarta os três blocos pendentes (até 60 ms). O pico no painel detalhado mede a amplitude do último bloco mono de 20 ms. Confira a recepção no Windows mesmo que o pico e o número de pacotes aumentem.
8. **Touchpad de precisão** (Windows Precision Touchpad) envia até cinco contatos como um quadro. Use o console fora do dock. Arraste com um dedo, role e faça pinça com dois, teste gestos de três ou quatro dedos configurados no Windows. A interpretação depende do driver e do sistema do host. O modo suspende os atalhos de toque para teclado e mouse. Desligue para recuperar os gestos locais. Pressione − e + para acessar o menu. Desde a B33, se a fila de entrada ficar cheia durante um gesto, retire os dedos e repita o gesto quando a conexão se recuperar.
9. **Super Commands** só aparece quando a entrada do aplicativo na lista do servidor contém comandos aceitos pelo cliente. Confira nome e ID antes de confirmar. O servidor pode executar ações elevadas. Use apenas um PC confiável. O ACK indica recebimento, sem informar resultado. Não repita automaticamente se a resposta se perder. O cliente usa a política HTTPS do pareamento existente. Pareamentos antigos podem não possuir chave pública fixada. Na B34, atalhos e Favoritos consultam a lista ao iniciar a transmissão. Ao confirmar um comando, o cliente confere novamente a lista do mesmo jogo. Se o nome ou o ID mudar, ele cancela o envio. Feche e reabra o menu para ver as alterações.

### Endereços e opções por host

Selecione um host e suba uma linha a partir de **Conectar** para **Adicionar novo endereço**. Digite um IPv4 ou nome de servidor, por exemplo `casa.exemplo:48989`. Sem porta, o cliente usa 47989. O mesmo nome pode servir a dois hosts em portas diferentes.

- **Conectar** procura uma rota disponível que confirme o pareamento. Se a primeira falhar, tenta a próxima.
- Em **Escolher endereço**, selecione uma linha disponível para usar apenas aquele endereço até sair da lista de jogos. **X** atualiza a disponibilidade. **Y** permite editar ou remover a linha. Mantenha pelo menos um endereço.
- **Excluir host** pede confirmação e retira o cadastro, os endereços, os ajustes locais e os favoritos desse host do Switch. Os perfis por jogo e o servidor ficam intactos.

Durante a transmissão, abra **− e + → Opções → Botões neste host**. O padrão é **Usar global**. Escolha **Sem inversão**, **Inverter A/B e X/Y** ou um layout personalizado. Isso afeta os botões enviados ao jogo. A navegação do aplicativo continua igual.

Em **− e + → Opções**, o título mostra o host atual. Cada alteração vale para ele em todas as rotas. Teclado, toque, Guia, vibração, volume, mouse, ajustes de imagem, estatísticas e log continuam seguindo o global até serem personalizados. **Voltar a usar os ajustes globais** lista somente os campos alterados. Escolha um campo ou todos e confirme. As mudanças de vídeo restauradas por essa lista valem na próxima abertura da transmissão.

**A partir da B82**, as escolhas confirmadas em **Foundation** e **Moonlight V+** valem para todos os jogos e endereços do mesmo host. O menu continua em **− e +**. A preferência de um host não muda o outro.

- **Foundation** lembra bitrate inicial ou fixo, modo adaptativo, FEC, FPS, resolução, ganho do TRRS e touchpad de precisão. O microfone exige nova ativação. O cliente nunca repete um Super Command.
- **Moonlight V+** lembra mira com ZL, eixo horizontal, sensibilidade, inversões, nível de zoom escolhido no menu, linha de estatísticas, posição, indicadores, roda e seus quatro atalhos. As ferramentas locais também funcionam por host. Zoom e touchpad são alternativas. A posição da imagem e os contatos dos dedos recomeçam a cada conexão.
- **Voltar a usar os ajustes globais** permite retirar uma escolha ou todas, com confirmação. Para mudar a resolução e os FPS de volta ainda durante a partida, use **Foundation → Restaurar perfil**. Um perfil temporário de rede continua valendo uma única vez.

O cliente só identifica a variante do Sunshine quando o servidor a informa. A aba **Foundation** depende dos recursos negociados na sessão. Sem eles, **Ferramentas locais** reúne as funções disponíveis de mira, zoom, painel e atalhos.

Na barra de bitrate em **Configurações**, toque e analógico têm metade da sensibilidade usual. O direcional vai ao próximo múltiplo de 0,5 Mbps na direção escolhida. De 10,1 Mbps, a seta direita leva a 10,5 e a esquerda a 10,0. As regras do ABR permanecem iguais.

Antes de voltar a uma versão anterior, faça uma cópia privada de `Moonlight-Switch/settings.json` com o aplicativo fechado. Uma versão antiga pode descartar os endereços extras e as opções por host ao salvar.

### Ferramentas do Moonlight V+ na B65

Durante a transmissão, abra o menu com **− e +** juntos ou use o atalho que você configurou. A aba **Moonlight V+** reúne quatro recursos opcionais.

| Recurso | Como usar |
|---|---|
| Mira com ZL | Escolha **Mouse** ou **Analógico D** e segure **ZL** no primeiro controle. O segundo modo funciona em jogos que não aceitam mouse e controle juntos. Ajuste a sensibilidade e a inversão de cada eixo. **Nativo** mantém o envio dos sensores ao PC. |
| Painel de uma linha | Ative **Mostrar linha V+**, escolha o canto e ligue os indicadores desejados. Os FPS mostram quadros novos. **RX** indica quantos chegaram ao cliente. O alvo e o vídeo útil podem ser diferentes. |
| Roda de atalhos | Ative **Segurar L3 + R3** se o atalho estiver livre. Pressione os dois analógicos, aponte com um deles ou com o direcional, solte os botões mantendo a direção e volte ao centro. Para cancelar, centralize antes de soltar ou pressione **B**. Escolha a função de cada direção no menu. |
| Zoom local | Selecione **1× · Gestos** ou um nível até 3×. Arraste com um dedo, amplie ou reduza com dois e toque com três para voltar a 1×. Um toque curto clica na posição ampliada. Escolha **Desligado** para voltar ao toque normal. Ativar o Touchpad de Precisão desliga o zoom e vice-versa. |

**Giro horizontal** fica abaixo de **Mira com ZL**. No portátil, use **Eixo Z** para girar o Switch mantendo a tela de frente para você. Em **Eixo Y**, mantenha o console em pé e aponte a tela para a esquerda ou a direita. Nos dois casos, incline para cima e para baixo para mover a mira na vertical (eixo X). A escolha vale para **Mouse** e **Analógico D** e fica salva para todos os jogos deste host. Perfis antigos usam **Eixo Z**. O modo **Nativo** continua enviando os três eixos ao PC.

**Inverter eixo X** troca esquerda e direita na saída da mira simulada. **Inverter eixo Y** troca cima e baixo. Ative um, os dois ou nenhum. Essas opções valem para o movimento gerado com ZL e preservam a leitura dos sensores e o movimento físico dos analógicos.

**1% low** usa o inverso do percentil 99 dos últimos 240 intervalos entre quadros novos. Aguarde pelo menos 100 intervalos. **PC** mede o preparo dos quadros informado pelo host. **RTT** mede ida e volta na rede e **Dec** mede a decodificação. Um traço indica que falta uma leitura válida. Essas medidas não incluem todo o tempo entre o botão e a TV.

Em **Foundation → Ganho do TRRS**, escolha de −20 a +20 dB. O padrão é 0 dB até escolher outro ganho para esse host. Com o microfone ligado, a barra ao lado de **MIC** indica o pico local após o ajuste. Aumentar o ganho também aumenta o ruído. O limitador reduz picos antes da codificação. **Silenciar** na roda só silencia o microfone ativo. Para transmitir, use o menu do microfone. Confira o recebimento no PC.

Ao abrir um jogo antigo, os ajustes de mira ainda sem escolha por host vêm do perfil anterior do jogo. A posição, os indicadores e os atalhos usam as preferências antigas até você personalizá-los para o host. A roda não executa comandos do servidor.

### Últimos ajustes por jogo

Na lista de um PC com Foundation pareado e sem jogo em execução, **A** usa o vídeo das configurações gerais com os ajustes do host. **ZR** aplica esses mesmos ajustes sobre o perfil do jogo. A partir da B36, o selo **ZR** na capa indica que há ajustes salvos. **ZR → Perfil** mostra resolução ou escala nativa, FPS, codec, bitrate inicial, ABR e FEC. Escolha **Iniciar**, **Esquecer** ou **B** para voltar.

Após **Encerrar aplicativo**, o jogo pode levar alguns segundos para fechar no PC. A partir da B36, o cliente consulta o estado até três vezes se o mesmo jogo ainda aparecer em execução. Se precisar, use **X** para atualizar a lista.

Ao sair normalmente da primeira transmissão de um jogo, o cliente guarda um perfil por PC e aplicativo. Alterações por host preservam esse perfil. O arquivo local `foundation-profiles.json` ao lado de `settings.json` guarda os perfis, o ABR e as preferências antigas. As demais escolhas por host ficam em `stream_options` no cadastro do host em `settings.json`. Mantenha os dois arquivos privados. A resolução Nativa acompanha a tela enquanto o host estiver sem resolução fixa.

Desde a B35, se a gravação for interrompida, o cliente prefere o último documento confirmado. As cópias completas que sobrarem recebem o sufixo `.saved-N`. Se aparecer um erro ao salvar, preserve os arquivos `foundation-profiles.json*` e confira o espaço livre do cartão. Arquivos desconhecidos ou incompletos podem bloquear a gravação.

### Escolher o bitrate adaptativo

A partir da B81, escolha o modo em **− e + → Foundation → Bitrate adaptativo**. A escolha confirmada, inclusive **Desligado**, fica salva para todos os jogos e endereços do mesmo host. Vale para **A**, favoritos, **ZR → Perfil** e retomadas, mesmo depois de fechar o Moonlight. O bitrate manual do host tem prioridade sobre a barra geral ou o perfil de vídeo escolhido. O alvo que varia durante a partida nunca vira a base salva.

Antes da primeira escolha por host, **ZR** ainda pode usar o ABR do perfil antigo. Depois, o perfil mostra o modo do host. Esquecer um jogo mantém a escolha do host. **Perfil temporário** continua iniciando com bitrate fixo. Uma falha de comunicação pode interromper a adaptação naquela sessão e mantém a preferência para a próxima abertura.

Abra a barra da sessão em **Foundation → Bitrate alvo** ou **Bitrate inicial**. Arraste o marcador ou use o direcional para ajustar em passos de 0,1 Mbps. **L/R** mudam 1 Mbps e **X** traz o valor da barra global para a prévia. Confira a prévia da faixa e pressione **A** para aplicar ou **B** para cancelar. O PC só recebe o valor confirmado.

Com ABR ligado, o valor selecionado vira o **Bitrate inicial**. Alterá-lo durante o jogo recalcula a faixa no mesmo modo. Desligar o ABR restaura o último valor inicial. Nada disso move a barra salva nas configurações.

| Modo | Faixa com base de 10 Mbps | Limite superior |
|---|---|---|
| Equilibrado | 3 a 20 Mbps | 2 × a base |
| Qualidade | 5 a 15 Mbps | 1,5 × a base |
| Baixa latência | 2 a 12 Mbps | 1,2 × a base |

O teto do PC e o limite do cliente de 100 Mbps prevalecem. Um teto alto não garante que o console consiga sustentá-lo. Comece com um valor moderado. O painel detalhado mostra base, faixa, alvo, tráfego de vídeo e quem toma as decisões. **Foundation** usa o controle do servidor. **Local** usa o Switch quando a API é incompatível, falha na configuração ou não confirma que a IA do servidor está desligada. A recuperação considera a carga de decodificação e as perdas antes do FEC.

**Quando o ABR aumenta o bitrate na B63.** Para subir acima do bitrate inicial, o cliente verifica se a recepção e a decodificação atingem pelo menos 90% dos FPS pedidos. Também confere a média de recebimento no intervalo entre duas medições do decodificador. Em 60 FPS, o mínimo para tentar subir é 54. Se a fonte entregar menos quadros, o cliente mantém o alvo atual e espera duas amostras seguidas em ritmo normal antes de voltar a tentar. Perdas, conexão ruim ou sobrecarga do decodificador ainda podem reduzir a taxa. Após uma redução, com a rede limpa, pelo menos metade dos FPS pedidos e o decodificador acompanhando, a taxa pode voltar gradualmente até a base. Uma cena lenta, por si só, não indica o limite do console. A condição de 90% e a recuperação até a base foram verificadas com taxas controladas no PC.

Na B29, quando a rede permanece estável e o bitrate fica no teto, o cliente envia ao Foundation uma em cada cinco amostras saudáveis. Continua avaliando perdas e tempo de decodificação a cada segundo. Na B40, a recusa específica do Foundation por ABR desativado também transfere o controle para o Switch. Uma resposta incerta ao feedback interrompe a adaptação para evitar aplicar a mesma alteração duas vezes. Se o PC confirmar que desligou o ABR e falhar ao restaurar o bitrate, o menu mostra o último alvo confirmado. A próxima conexão inicia com ABR desligado.

Na B48, se o Switch precisar reduzir o bitrate por sobrecarga do decodificador ou alerta de conexão ruim, uma perda de até 2% dos quadros permite que ele envie a redução diretamente. Acima desse valor, o Foundation continua recebendo o aviso de perda para decidir o ajuste. O modo, o bitrate inicial e os limites permanecem os mesmos.

### Testar a rede

Com o PC pareado e sem aplicativo em execução, pressione **R** na lista de aplicativos. **Testar rede** aparece quando o Foundation anuncia o teste v1. **B** cancela. A B76 pede 512 KiB por HTTPS para caber no prazo de envio do Foundation em conexões lentas. Respeita os limites anunciados pelo PC, até 4 MiB. Se o download ficar incompleto, o aplicativo descarta a medição. Dispensa iPerf.

O resultado mostra a velocidade de download, o tempo de resposta HTTPS e sua variação. A sugestão reserva 35% da banda medida, arredonda para baixo em passos de 0,5 Mbps e considera até 10 Mbps para 720p60 e 20 Mbps para 1080p60. São pontos de partida. O teste curto não mede perda de vídeo, decodificação ou estabilidade durante o jogo. Os ajustes e o ABR permanecem como estavam.

Se o bitrate inicial superar a sugestão em mais de 15%, escolha **Manter bitrate** ou **Só bitrate** antes de abrir o jogo. **B** cancela o início. Só vale um teste concluído nos últimos 30 minutos para o mesmo PC e endereço. Retomar um jogo em andamento não exibe o aviso.

Na B65, **Perfil temporário** aparece quando uma resolução ou taxa de quadros menor se ajusta à estimativa. Confira os valores antes de escolher. Vale só para essa sessão, com bitrate fixo, mantendo codec e FEC. Trocar de tela entre a oferta e a conexão invalida o perfil temporário. A opção preserva o perfil de vídeo salvo e a barra global.

### Escolher a proteção contra perdas

Em **Foundation → FEC (reconectar)**, **Servidor** usa a política definida no PC, que pode ser fixa ou automática. É o padrão até escolher outra política para este host. **Adaptativo** solicita ao Foundation que ajuste a paridade com base nos relatórios do cliente. Em rede estável, o servidor pode reduzir a paridade até zero. Uma perda repentina pode então afetar os primeiros quadros antes de o servidor reagir. Uma política fixa no PC pode ajudar com perdas súbitas, com o custo de enviar dados extras.

O controle só aparece com suporte negociado. Mudar a preferência reconecta sem fechar o aplicativo no PC. A escolha sobrevive às trocas de perfil da mesma sessão. No painel, `FEC host` ou `FEC auto` identifica a preferência pedida, e o percentual mostra o bloco recebido. Não é necessário alterar a configuração do servidor. Desde a B29, **Session** mostra a porcentagem de pacotes de dados ausentes antes da correção entre todos os blocos observados na conexão. Um quadro totalmente ausente pode ficar fora desse cálculo. O contador **Frames missing at decoder input** inclui quadros que chegaram, mas foram descartados porque a fila encheu ou o decodificador precisou de uma nova referência.

A partir da B45, **Frame gaps** conta números de quadro ausentes entre os blocos observados. Se houve um salto e os blocos medidos não mostraram perdas, o cliente deixa de enviar o resumo daquele segundo. O Foundation consegue distinguir essa lacuna de um período sem perdas. O tamanho do quadro ausente continua desconhecido. Um mesmo quadro pode aparecer nos dois contadores. Evite somá-los.

Na B49, o cliente também pode omitir o resumo se faltar um bloco inteiro de um quadro recebido em partes. Se o número desse quadro chegou, ele fica fora da contagem de **Frame gaps**. Os pacotes dos blocos observados continuam na estatística. Se houver perdas mensuráveis no mesmo intervalo, o cliente as envia ao Foundation.

**Frames missing at decoder input** conta saltos na numeração dos quadros entregues ao decodificador. A espera por uma nova referência de vídeo ou a limpeza de uma fila cheia também pode aumentar esse total. Não some os dois contadores.

### Configurar um Super Command no Foundation

Na interface do Foundation, abra **Applications**, edite o aplicativo desejado e procure **Menu Commands**. Para um teste simples no Windows, adicione o nome `Abrir Calculadora` e o comando `calc.exe`, com a elevação do comando desligada. Mantenha o campo de execução principal do aplicativo como está. Salve a entrada. No Switch, atualize a lista com **X**, inicie ou retome esse aplicativo e abra **− e + → Foundation → Super Commands**. Selecione o nome, confira o identificador e confirme. O comando só existe para os aplicativos em que foi configurado. O menu de opções do Moonlight continua acessível mesmo sem comandos.

## Compilar em Linux x86-64

Requer Git, CMake, Make, patch, Python 3, curl, tar e ferramentas GNU. Dentro do repositório na revisão desejada, rode os comandos abaixo. O primeiro baixa uma camada devkitpro/devkita64 por SHA-256 e imprime o comando export para a sessão atual. Execute essa linha antes do segundo comando. O SDK fica isolado e não contém switch-enet.

```bash
bash scripts/foundation-sdk.sh
# Execute o export DEVKITPRO impresso acima.
JOBS=6 bash scripts/foundation-build.sh
```

O segundo script clona o HEAD local em diretório temporário, baixa os submódulos fixados, configura Release com Deko3D e usa os shaders versionados na cópia. Imprime o diretório e hashes de `client/build/switch/Moonlight.nro` e do ELF para símbolos. Não inclui modificações sem commit. Mantenha o diretório relativo `build/switch` do script. O GCC normaliza os caminhos temporários do código e do SDK para que o identificador de compilação seja reproduzível. Para depurar no GDB, use `set substitute-path /src/Moonlight-Switch /caminho/do/clone`. Confira o SHA-256 do pacote recebido no diretório que contém SHA256SUMS. Não use o hash de uma compilação diferente.

Para os testes locais, use GCC/G++ e os pacotes de desenvolvimento de libexpat, Jansson e OpenSSL. Rode `bash tests/foundation/run.sh` e os scripts Python `scripts/test_*.py`. Com Mbed TLS de desenvolvimento, use `TEST_MBEDTLS=1 bash tests/foundation/run.sh` para cobrir também a biblioteca usada pelo Switch. O gerador de perda é exclusivo de árvores descartáveis de laboratório. Nunca empacote sua saída.

Para montar o ZIP com documentação, licenças e hashes, use `bash scripts/foundation-package.sh /caminho/temporario/client /caminho/novo/pacote`. O primeiro argumento aponta para o clone compilado pelo script de build. Use um diretório de saída novo e uma árvore que não tenha sido usada para injeção de perda. O empacotamento requer zip e unzip. Verifique o conteúdo extraído com `sha256sum -c SHA256SUMS`.

## Manutenção e licenças

O protocolo fica em `app/src/foundation`. O adaptador HTTPS usa o cliente pareado em `libgamestream`. O adaptador de áudio do Switch fica em `streaming/switch/Headset.cpp`. O CMake aplica o patch em cópias de seis unidades do common-c, sem mudar o gitlink. Em atualizações do upstream, verifique o patch, os números de recursos e os formatos de pacote antes de compilar. O suporte adicional é condicionado ao Switch original. Nenhum trabalho foi iniciado para outros consoles.

No Switch 1, `app/src/switch/focus.patch` também ajusta cópias de `application.cpp`, `box.cpp` e `touch/tap_gesture.cpp` do Borealis. As alterações cuidam da restauração do foco, da remoção de controles e da validade das ações de entrada. O ZIP inclui o NOTICE original do Borealis e os demais avisos em `docs/licenses/`.

A partir da B52, `app/src/switch/deko3d.patch` protege o desenho da interface quando um texto vazio não gera vértices ou quando o Switch não consegue reservar memória para eles. O ajuste é aplicado a uma cópia de `dk_renderer.cpp` durante a compilação. O teste isolado no portátil abriu os dois teclados e liberou as teclas ao fechar. Em uma sessão separada na B52, o teclado compacto abriu e reabriu durante a transmissão e permitiu escrever e apagar texto no PC.

**Modo mouse e teclado.** Em **Opções → Entrar no modo de mouse**, ZR e ZL enviam os cliques esquerdo e direito com a configuração padrão. X abre o teclado e B volta ao mouse. A partir da B53, o cliente solta os cliques ao abrir o teclado, sair do painel ou perder o foco. Se estiver segurando um gatilho, solte e pressione novamente para clicar.

Na B58, os teclados compacto e completo soltam as teclas quando o aplicativo perde o foco. Se você sair com Shift, Ctrl ou Alt ativado, selecione o modificador de novo ao voltar. Um toque interrompido não deve acionar a tecla na volta. Se estiver segurando o botão de confirmação, solte antes de pressioná-lo novamente.

Na B59, os atalhos do controle seguem a mesma regra. **L e R** movem o cursor para a esquerda e para a direita, **Y** insere um espaço e **X** apaga o caractere anterior. Solte X depois de abrir o teclado. Se estiver segurando um atalho ao voltar ao aplicativo, solte o botão antes de usá-lo novamente.

Na B61, se a fila de entrada estiver cheia ao fechar o teclado, o cliente tenta soltar a tecla nos próximos quadros da mesma conexão. Quando a transmissão reconecta, a nova conexão começa sem as teclas pendentes da anterior.

**Vibração na Steam.** No Big Picture, se aparecer **PS4 Controller** e o controle não vibrar, abra **Configurações → Controle → PS4 Controller → Detalhes → Calibração e config. avançadas → Config. de saída**. Se **Vibração do jogo** já estiver ligada, experimente desligar e ligar de novo. O painel **Calibração do giroscópio** permite observar os três eixos sem iniciar uma calibração.

Preserve [a licença do cliente](../LICENSE) e os avisos originais. Referências consultadas e atribuições adicionais:

- [Moonlight-Switch](https://github.com/XITRIX/Moonlight-Switch/tree/5a53717d001ef2d42b1fc67911e59cb5956e6e7e) e moonlight-common-c fixado em 0f8d8f8.
- [qiin2333/moonlight-common-c](https://github.com/qiin2333/moonlight-common-c/tree/39e442e1f30c5687bab370f82f9f908063c8113f), GPLv3. Microphone.c adapta MicrophoneStream.c e Touchpad.inc usa o formato e a fila descritos em Input.h e InputStream.c.
- [Moonlight V+ Android](https://github.com/qiin2333/moonlight-vplus/tree/00a71142dde1de6b331b24f3df392ff7dca040cf) como referência das faixas de ABR, da troca manual e do teste de rede. [Moonlight Qt](https://github.com/qiin2333/moonlight-qt/tree/313ebb7d99a288aec704addac43f9a75f55524c1) para o tratamento das respostas do Foundation.
- [Temporização do Moonlight V+](https://github.com/qiin2333/moonlight-common-c/blob/e789d27a75f6c8d435bed3fac6512fe65f0fbe91/src/VideoStream.c) e [repetição de quadros do Foundation](https://github.com/AlkaidLab/foundation-sunshine/blob/344242d644835f6b00880cce5558d277a30a146c/src/video_idle_policy.h) como referências para a detecção de interrupções na B64.
- [Foundation Sunshine instalado](https://github.com/qiin2333/Sunshine/tree/d1bf61510a20169f012deb1d8035ab9fe952696e) e [revisão consultada](https://github.com/qiin2333/Sunshine/tree/a6c372acf9d3902067bbdbf0c82931487007c98f). Referências de protocolo em nvhttp, RTSP, stream e input.
- [libnx](https://github.com/switchbrew/libnx/blob/v4.12.0/nx/source/services/audin.c) para captura. O pipeline de reprodução continua em Audren.

## Confirmar o microfone no Windows

Use a B46 ou posterior. Até a B45a, o cliente podia acrescentar bytes ao fim de cada quadro Opus. O medidor podia reagir mesmo com áudio distorcido. O ensaio local com dados sintéticos confirmou a correção do formato. No portátil, o Foundation recebeu os pacotes da B51 e da B61 e acompanhou o mudo e o retorno na B51. Na B61, o teste de microfone do Windows detectou o áudio do headset no **CABLE Output** e a amostra foi ouvida no PC.

### Como isolar a rota do PC

1. Com o microfone do Switch desligado e sem uma sessão de microfone ativa, use o teste de tom do Foundation. Na rota [VB-CABLE](https://vb-audio.com/Cable/), o [Foundation envia o som ao dispositivo de reprodução](https://github.com/AlkaidLab/foundation-sunshine/blob/344242d644835f6b00880cce5558d277a30a146c/src/platform/windows/mic_write.cpp#L149-L166) **CABLE Input**. O jogo recebe o sinal pela entrada de gravação **CABLE Output**. Na conferência da B61, essa barra reagiu ao tom e voltou ao repouso. As entradas da Steam são independentes.
2. Para conferir a voz, selecione **Transmitir** e fale perto do microfone. O pico do Switch inclui qualquer deslocamento constante do sinal. Pacotes aceitos e um pico acima de zero não bastam para confirmar voz audível. Com um ouvinte no PC, confira a clareza da fala, o silêncio no mudo, a volta da voz e o fim da transmissão ao desligar.

Abra `mmsys.cpl` no computador do Foundation e selecione **Gravação**. Observe o medidor de **Sunshine Virtual Microphone** quando o destino automático usar o dispositivo virtual do servidor, ou de **CABLE Output** se o backend ativo for VB-CABLE. O dispositivo padrão do Windows pode ser diferente da entrada ativa da sessão. A opção USB/IP exibida no painel do Foundation descreve o dispositivo virtual criado no PC. O console usa somente o conector TRRS. Não é necessário mudar o dispositivo padrão para medir o nível.

### Log de conexão da B12

Em Opções, ative **Mostrar logs** para ver os eventos do cliente. Se a negociação já passou, consulte também **Estatísticas da transmissão → Detalhadas**. Com o canal preparado, a linha TRRS mostra OFF, MUTE ou ON e o número de datagramas locais enviados desde o início da captura. O contador zera ao desligar. O log inclui o anúncio SDP, a porta UDP aceita no SETUP, a abertura de BuiltInHeadset, o primeiro envio criptografado e o total ao encerrar. O envio não confirma que o jogo recebeu a voz. A versão para Switch 1 não cria um arquivo startup.log dedicado a esses eventos.

O campo Active backend no painel administrativo do Foundation identifica a rota do Windows. No modo Automatic, o servidor tenta o dispositivo virtual próprio antes do cabo. O [host pode selecionar o cabo como entrada padrão](https://github.com/AlkaidLab/foundation-sunshine/blob/344242d644835f6b00880cce5558d277a30a146c/src/platform/windows/mic_write.cpp#L593-L632) durante a sessão. Se o jogo usar o padrão CABLE Output e o servidor indicar USB/IP microphone, selecione Sunshine Virtual Microphone no jogo ou configure o destino VB-CABLE no servidor, quando desejado. Cada escolha deve ser conferida no medidor do dispositivo correspondente. A API administrativa de estado não integra a sessão GameStream pareada.

## Pacotes no painel detalhado

Na B47, **Frame data** mede em Mbps os quadros completos de vídeo após a recuperação, antes da fila de decodificação. Inclui os dados reconstruídos. Exclui o preenchimento do último pacote, os cabeçalhos de transporte, o áudio e a paridade. Aparece com a extensão de FEC v1. Aguarde a primeira janela de um segundo. **N/A** indica que ainda faltam dados válidos ou que a medição venceu.

**Decoder input** é o antigo **Video payload**. A entrada do decodificador pode incluir bytes de preenchimento em H.264 e HEVC. Também pode receber menos quadros quando o cliente espera uma nova imagem de referência. As janelas dos dois indicadores começam em pontos diferentes. Confira uma sequência de leituras na mesma cena. Nenhum deles mede o consumo total da rede nem confirma que o codificador aplicou um ajuste.

A partir da B44, **Video packets expected** soma os pacotes de dados e de paridade previstos nos blocos observados. Um bloco que não chegou pode ficar fora das duas contagens. O percentual de FEC é relativo aos dados do bloco. Em blocos pequenos, a paridade pode superar 100%.

**Audio packets** conta os pacotes de áudio que passam pela fila de recuperação. Quando a biblioteca envia o áudio diretamente ao decodificador por incompatibilidade do FEC, a contagem pode ficar em zero. **Recovered** indica quantos pacotes de áudio o cliente recuperou por FEC. **Failed blocks** indica em quantos blocos de áudio o cliente desistiu da recuperação. Os contadores recomeçam a cada conexão. Para avaliar o som, confira também os alto-falantes ou a TV. A transmissão do microfone tem um indicador próprio.

## Memória no painel detalhado

A partir da B13, a linha **Heap used / arena** indica quanto o alocador da newlib mantém ocupado e o tamanho da área obtida do sistema, em MiB. **Process** é o total reportado pelo kernel, que pode incluir a área reservada pela libnx. Não some os valores. Uma área reservada constante pode esconder crescimento do heap. Recursos alocados fora da newlib podem escapar dessa contagem.

A amostragem ocorre a cada cinco segundos com o painel detalhado visível. Para procurar crescimento progressivo, aguarde a estabilização, alterne entre perfis e compare o uso ao retornar ao mesmo perfil, na mesma cena. Um aumento isolado ao trocar de resolução pode corresponder a buffers reutilizáveis.
