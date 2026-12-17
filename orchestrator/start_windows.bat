@echo off
setlocal
cd /d "%~dp0"

if not exist ".venv\Scripts\python.exe" (
    echo Criando ambiente Python local...
    py -3 -m venv .venv
    if errorlevel 1 (
        echo ERRO: Python 3 nao foi encontrado. Instale Python 3.10 ou superior.
        pause
        exit /b 1
    )
)

if not exist ".env" (
    copy ".env.example" ".env" >nul
    echo Arquivo .env criado a partir do exemplo.
    echo Edite orchestrator\.env e configure AIGE_WORKSPACE e OPENAI_API_KEY.
    pause
    exit /b 1
)

where cmake >nul 2>nul
if errorlevel 1 (
    echo AVISO: CMake nao foi encontrado no PATH. A API iniciara, mas a compilacao automatica nao funcionara.
)

echo Instalando ou atualizando dependencias...
".venv\Scripts\python.exe" -m pip install --disable-pip-version-check -r requirements.txt
if errorlevel 1 (
    echo ERRO: falha ao instalar dependencias.
    pause
    exit /b 1
)

echo.
echo Iniciando AIGE Orchestrator em http://127.0.0.1:8765
echo Mantenha esta janela aberta enquanto usar os recursos de IA no editor.
".venv\Scripts\python.exe" -m uvicorn app.main:app --host 127.0.0.1 --port 8765 --env-file .env
