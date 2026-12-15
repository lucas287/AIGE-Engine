# AIGE Roadmap

Este documento separa funcionalidades existentes, validações pendentes e recursos ainda planejados. Uma compilação aprovada não é considerada prova de que a aplicação foi aberta e testada em um computador Windows limpo.

## 1. Fundação e editor nativo

- [x] Projeto C++20 com CMake e módulos separados.
- [x] SDL3 e janela nativa.
- [x] OpenGL 3.3 Core e GLAD.
- [x] GLM e transformações 3D.
- [x] Dear ImGui com docking.
- [x] Viewport 3D, Hierarchy, Inspector, Console e Asset Browser.
- [x] Criação, seleção, duplicação e exclusão de entidades.
- [x] Transformações e histórico inicial de undo/redo.
- [x] Serialização versionada de cenas.
- [x] Diálogos nativos de abrir/salvar cenas.
- [x] Criação/abertura de projetos e projetos recentes.
- [x] Estrutura de projeto com Assets, Scenes e Scripts.
- [ ] Validar manualmente o fluxo de abrir/salvar projetos e cenas em Windows.
- [ ] Validar fechar/descartar/cancelar alterações não salvas.
- [ ] Validar diálogos nativos de arquivo no computador-alvo.
- [ ] Melhorar acessibilidade, atalhos e mensagens de erro do editor.

## 2. Renderização e recursos

- [x] Renderização básica de entidades, grade e viewport.
- [x] Componentes de câmera e luz direcional.
- [x] Materiais editáveis, texturas e suporte inicial a shaders/iluminação.
- [x] Loader OBJ e testes automatizados de parsing.
- [x] Loader de imagens e testes automatizados.
- [ ] Validar a importação e renderização de um OBJ real de ponta a ponta no editor e no Play mode.
- [ ] Melhorar suporte a materiais e texturas associados aos modelos importados.
- [ ] Melhorar seleção/picking de malhas complexas.
- [ ] Sombras, pós-processamento e pipeline de materiais mais completo.
- [ ] Terreno, vegetação e ferramentas de edição de mundo.
- [ ] Partículas e efeitos visuais.
- [ ] Áudio e mixer.
- [ ] Animação esquelética e state machines.
- [ ] Hot reload de scripts e recursos.

## 3. Física, personagem e gameplay

- [x] Física inicial com passo fixo, gravidade, restituição e colisores AABB.
- [x] Broadphase inicial e estatísticas de colisão.
- [x] Helpers de movimento, grounded check e salto para personagem.
- [x] Ponte Lua para ações de entrada e física.
- [x] Exemplos Lua de controle e câmera em terceira pessoa.
- [ ] Testar movimento de personagem contra paredes, cantos, rampas e terrenos irregulares.
- [ ] Resolver limitações de colisão, empilhamento, rotação e formas de collider.
- [ ] Controlador completo de personagem e integração de animação.
- [ ] Navegação/pathfinding e IA de agentes de jogo.
- [ ] Sistema de salvamento de estado de gameplay.

## 4. Lua 5.4

- [x] Código-fonte Lua 5.4 compilado como biblioteca estática pelo CMake.
- [x] Runtime Lua e bindings controlados para entidades, input e física.
- [x] Sandbox sem bibliotecas irrestritas de sistema/arquivos.
- [x] Testes de runtime Lua e ScriptSystem aprovados na CI.
- [ ] Validar scripts reais em Play mode no Windows.
- [ ] Melhorar mensagens de erro, rastreamento de linha e depuração.
- [ ] Hot reload com controle seguro de estado.

## 5. IA da AIGE

- [x] Serviço FastAPI e tarefas persistidas.
- [x] Provider mock para testes sem chave.
- [x] Provider OpenAI com saída estruturada.
- [x] Contexto de projeto limitado por quantidade e tamanho de arquivos.
- [x] Exclusão de symlinks da coleta de contexto.
- [x] Redação de credenciais comuns e tokens Bearer.
- [x] Conteúdo do projeto tratado como dado não confiável.
- [x] Validação tipada das ações e aprovação humana explícita.
- [x] Ponte local versionada para entregar planos aprovados ao editor.
- [x] Snapshot limitado da cena em memória do editor C++ enviado ao planejador, incluindo alterações ainda não salvas.
- [x] Validação do snapshot da cena ao receber a tarefa e prioridade sobre arquivos de cena salvos no contexto da IA.
- [x] Testes de regressão para validação e segurança; suíte do orquestrador aprovada em execução registrada.
- [ ] Adaptador Anthropic, caso seja necessário e aprovado.
- [x] Sistema limitado de propostas de alteração de arquivos com diff revisável, verificação de hash e backup, sujeito a aprovação.
- [x] Execução controlada de build/teste com comandos CMake/CTest permitidos, prévia, aprovação e limites.
- [x] Diagnóstico de falhas de build e análise somente leitura; correções propostas não são aplicadas automaticamente.
- [ ] Ampliar a ponte para mais recursos do editor, preservando validação e aprovação.
- [ ] Fluxo de reparo limitado ponta a ponta com aprovação, backup, rollback e nova validação.
- [ ] Fluxo ponta a ponta comprovado: planejar, aprovar, aplicar, compilar, abrir e jogar um protótipo.

## 6. Interface desktop React/Electron

- [x] Estrutura inicial React, Vite e Electron.
- [x] Layout visual inicial e chamada HTTP para criar uma tarefa no orquestrador.
- [ ] Criar/selecionar projetos reais pela interface.
- [ ] Conectar os controles de cena, scripts e console a funções reais.
- [ ] Remover ou implementar botões demonstrativos.
- [ ] Integrar status de tarefas, planos, aprovações e recibos de aplicação.
- [ ] Empacotar a aplicação desktop e validar instalação/atualização.
- [ ] Testar reconexão e mensagens quando o orquestrador estiver offline.

## 7. Estabilização, testes e distribuição

- [x] Build Windows x64 aprovado na CI no commit `7c3b9b5` (run #49571852192).
- [x] 10/10 testes C++ aprovados na CI no commit `0b3488a3ea6c3aa86b0178e54b5473b236fde529`, incluindo orçamento de instruções Lua e isolamento de falhas por entidade; pacote Windows preparado e publicado (run #49604938262).
- [x] Build do Desktop Shell aprovado na CI (run #49604938352, commit `0b3488a3ea6c3aa86b0178e54b5473b236fde529`).
- [x] 80 testes do Orchestrator aprovados na CI (run #49571832205).
- [ ] Teste de inicialização real do executável em Windows limpo.
- [x] Inspecionar a tabela de imports do executável e da SDL3.dll no pacote (dependências do Windows identificadas; inicialização real ainda pendente).
- [ ] Teste manual com GPU e driver do computador-alvo.
- [ ] Smoke tests automatizados para inicialização, projetos, editor e Play mode.
- [ ] Melhorar cobertura de testes e testes de integração.
- [ ] Revisar avisos/depreciações das GitHub Actions.
- [ ] Criar pacote reproduzível, instalador e fluxo de primeira execução.
- [ ] Documentar hardware suportado e limitações conhecidas.
- [ ] Definir licença do projeto com decisão explícita do proprietário.

## 8. Primeiro jogo: RPG medieval dark fantasy de sobrevivência

Todos os itens abaixo são planejamento do jogo, não funcionalidades já implementadas na engine.

- [ ] Protótipo jogável com personagem, câmera, movimentação e região pequena.
- [ ] Combate, armas, armaduras, equipamentos e magia.
- [ ] Inventário, coleta, sobrevivência, culinária e crafting.
- [ ] Construção modular de casas, bases e fortalezas.
- [ ] Biomas, clima, ciclo dia/noite e exploração.
- [ ] Criaturas, animais, inimigos e chefes.
- [ ] NPCs com rotinas, profissões, relações e diálogos.
- [ ] Missões, história, facções, reputação e diplomacia.
- [ ] Mineração, metalurgia, forja, melhorias e itens lendários.
- [ ] Cavalos, barcos, navegação e ilhas.
- [ ] Domesticação, vínculo, montaria e voo de dragões.
- [ ] Agricultura, criação de animais e economia de vilas.
- [ ] Cercos, guerras, territórios e eventos dinâmicos.
- [ ] Salvamento persistente do mundo e progresso.

## 9. Multiplayer

A arquitetura deve considerar mundos privados e servidores públicos desde o início, mesmo que o primeiro protótipo seja single-player.

- [ ] Definir protocolo, autoridade do servidor e modelo de replicação.
- [ ] Servidor autoritativo para movimento, combate, inventário e mundo.
- [ ] Sessões privadas com convite e servidores dedicados/públicos.
- [ ] Protótipo de 4 jogadores em uma sessão.
- [ ] Evoluir capacidade inicial para 4–8 jogadores por mundo.
- [ ] Persistência, reconexão e recuperação de sessão.
- [ ] Segurança, anti-cheat, permissões de construção e proteção anti-grief.
- [ ] Otimização de rede e testes de carga.

## Próxima sequência

1. Validar o pacote Windows em ambiente limpo e revisar suas dependências.
2. Fechar os fluxos principais do editor e validar OBJ/Play mode.
3. Melhorar física, personagem, animação e recursos 3D.
4. Completar a integração segura da IA e a interface desktop.
5. Definir a arquitetura multiplayer antes de expandir o RPG.
6. Construir o protótipo jogável e avançar por sistemas de sobrevivência e mundo.
