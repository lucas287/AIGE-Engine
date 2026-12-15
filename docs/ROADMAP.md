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
- [x] Testes de regressão para validação e segurança; suíte do orquestrador aprovada em execução registrada.
- [ ] Adaptador Anthropic, caso seja necessário e aprovado.
- [ ] Edição geral de arquivos com diff revisável.
- [ ] Snapshots e rollback de alterações feitas pela IA.
- [ ] Ponte ampliada para mais recursos do editor.
- [ ] Execução controlada de build/teste com comandos permitidos e logs capturados.
- [ ] Diagnóstico de falhas e reparos limitados, sempre com aprovação e rollback.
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

- [x] Build Windows x64 aprovado na CI no commit `df7c061`.
- [x] 10/10 testes C++ aprovados nessa execução.
- [x] ZIP Windows gerado e publicado como artefato de CI.
- [ ] Teste de inicialização real do executável em Windows limpo.
- [ ] Verificar dependências transitivas do executável e SDL3.dll no pacote.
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
