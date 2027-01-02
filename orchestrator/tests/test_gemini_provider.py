import json

from app import main, providers


def test_gemini_provider_generates_actions_with_structured_json(monkeypatch):
    monkeypatch.setenv("GEMINI_API_KEY", "test-gemini-key")
    monkeypatch.setenv("GEMINI_MODEL", "gemini-3.8-flash")
    captured = {}

    class FakeResponse:
        def raise_for_status(self):
            return None

        def json(self):
            return {
                "candidates": [{
                    "content": {"parts": [{"text": json.dumps({
                        "actions": [{"type": "create_scene", "name": "GeminiWorld"}]
                    })}]},
                    "finishReason": "STOP",
                }]
            }

    def fake_post(url, headers=None, json=None, timeout=None):
        captured.update(url=url, headers=headers, payload=json, timeout=timeout)
        return FakeResponse()

    monkeypatch.setattr(providers.httpx, "post", fake_post)
    actions = providers.generate_actions("Create a small world", [], provider="gemini")

    assert actions == [{"type": "create_scene", "name": "GeminiWorld"}]
    assert captured["url"] == "https://generativelanguage.googleapis.com/v1beta/models/gemini-3.8-flash:generateContent"
    assert captured["headers"]["x-goog-api-key"] == "test-gemini-key"
    assert captured["payload"]["generationConfig"]["responseMimeType"] == "application/json"
    assert captured["payload"]["generationConfig"]["responseSchema"]["type"] == "object"
    assert captured["timeout"] == 180.0
    assert main.GeneratePlanRequest(provider="gemini").provider == "gemini"


def test_gemini_schema_converts_nullable_types_and_removes_null_enum_values():
    schema = providers._gemini_response_schema({
        "type": "object",
        "properties": {
            "name": {"type": ["string", "null"]},
            "kind": {"type": ["string", "null"], "enum": ["tree", "rock", None]},
        },
        "required": ["name", "kind"],
        "additionalProperties": False,
    })
    assert schema["properties"]["name"] == {"type": "string", "nullable": True}
    assert schema["properties"]["kind"] == {
        "type": "string", "nullable": True, "enum": ["tree", "rock"]
    }
    assert "additionalProperties" not in schema


def test_gemini_provider_requires_api_key(monkeypatch):
    monkeypatch.delenv("GEMINI_API_KEY", raising=False)
    try:
        providers.generate_actions("Create a world", [], provider="gemini")
    except providers.ProviderError as exc:
        assert "GEMINI_API_KEY" in str(exc)
    else:
        raise AssertionError("Expected missing Gemini API key to fail")
