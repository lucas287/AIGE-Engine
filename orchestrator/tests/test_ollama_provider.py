import json

from app import main, providers


def test_ollama_provider_generates_actions_without_openai_key(monkeypatch):
    monkeypatch.delenv("OPENAI_API_KEY", raising=False)
    monkeypatch.setenv("OLLAMA_BASE_URL", "http://127.0.0.1:11434/")
    monkeypatch.setenv("OLLAMA_MODEL", "llama3.1:8b")
    captured = {}

    class FakeResponse:
        def raise_for_status(self):
            return None

        def json(self):
            return {
                "message": {
                    "content": json.dumps({
                        "actions": [{"type": "create_scene", "name": "LocalWorld"}]
                    })
                }
            }

    def fake_post(url, json=None, timeout=None):
        captured["url"] = url
        captured["payload"] = json
        captured["timeout"] = timeout
        return FakeResponse()

    monkeypatch.setattr(providers.httpx, "post", fake_post)

    actions = providers.generate_actions(
        "Create a small playable world", [], provider="ollama"
    )

    assert actions == [{"type": "create_scene", "name": "LocalWorld"}]
    assert captured["url"] == "http://127.0.0.1:11434/api/chat"
    assert captured["payload"]["model"] == "llama3.1:8b"
    assert captured["payload"]["format"] == providers.ACTION_SCHEMA
    assert captured["payload"]["stream"] is False
    assert captured["payload"]["options"]["num_ctx"] == 16384
    assert captured["timeout"] == 180.0
    assert main.GeneratePlanRequest(provider="ollama").provider == "ollama"
