from fastapi.testclient import TestClient

from central.app import app


def test_simulator_api_and_export_contract() -> None:
    with TestClient(app) as client:
        response = client.post("/api/gateway", json={"mode": "simulator"})
        assert response.status_code == 200
        assert response.json()["gateway"]["name"] == "simulator"
        response = client.post("/api/session/start", json={"actor": "test", "reason": "api"})
        assert response.status_code == 200
        response = client.post("/api/simulator/towers/0/buttons", json={"yellow": True, "pink": False})
        assert response.status_code == 200
        response = client.post("/api/simulator/advance", json={"milliseconds": 5_000})
        assert response.status_code == 200
        assert response.json()["towers"][0]["owner"] == 1
        response = client.post("/api/simulator/towers/0/buttons", json={"yellow": False, "pink": False})
        assert response.status_code == 200
        assert client.get("/api/export/json").status_code == 200
        assert client.get("/api/export/csv").headers["content-type"].startswith("text/csv")


def test_static_dashboard_is_served() -> None:
    with TestClient(app) as client:
        response = client.get("/")
        assert response.status_code == 200
        assert "DOMINATION" in response.text
