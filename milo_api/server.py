import os
import asyncio
from fastapi import FastAPI, WebSocket, WebSocketDisconnect, Depends, HTTPException, Header

app = FastAPI(title="MILO Mobile Control API")

# Concept 5: Load the secret token from an environment variable (never hardcode real secrets)
API_TOKEN = os.getenv("MILO_API_TOKEN", "dev-secret-token")


def verify_token(authorization: str = Header(default="")):
    """Checks for 'Authorization: Bearer <token>' and returns 401 if missing or wrong."""
    if authorization != f"Bearer {API_TOKEN}":
        raise HTTPException(status_code=401, detail="Unauthorized")


# Concept 6: In-memory stub data matching the shape your routes/app expect
STUB_DEVICES = [
    {"id": "light.kitchen_lights", "name": "Kitchen Lights", "state": "on"},
    {"id": "switch.living_room_fan", "name": "Living Room Fan", "state": "off"},
]


def stub_find_device(device_id: str):
    for device in STUB_DEVICES:
        if device["id"] == device_id:
            return device
    return None


# Concept 1: REST (HTTP) routes
@app.get("/health")
async def health():
    return {"status": "ok", "robot": "milo"}


@app.get("/devices", dependencies=[Depends(verify_token)])
async def list_devices():
    return {"devices": STUB_DEVICES}


@app.post("/devices/{device_id}/turn_on", dependencies=[Depends(verify_token)])
async def turn_on_device(device_id: str):
    device = stub_find_device(device_id)
    if device is None:
        raise HTTPException(status_code=404, detail=f"Device '{device_id}' not found")
    device["state"] = "on"
    return {"status": "ok", "device": device}


@app.post("/devices/{device_id}/turn_off", dependencies=[Depends(verify_token)])
async def turn_off_device(device_id: str):
    device = stub_find_device(device_id)
    if device is None:
        raise HTTPException(status_code=404, detail=f"Device '{device_id}' not found")
    device["state"] = "off"
    return {"status": "ok", "device": device}


# Concept 3: Stubbed WebRTC signaling endpoint
@app.post("/webrtc/offer", dependencies=[Depends(verify_token)])
async def webrtc_offer(offer: dict):
    # Later, aiortc will generate a real SDP answer here
    return {"type": "answer", "sdp": "stub-sdp-answer"}


# Concept 2 & 4: Persistent two-way WebSocket on the same port using async
@app.websocket("/ws")
async def websocket_endpoint(websocket: WebSocket):
    # Check token from query string (e.g., ws://localhost:8000/ws?token=dev-secret-token)
    token = websocket.query_params.get("token")
    if token != API_TOKEN:
        await websocket.close(code=1008)  # Policy Violation
        return

    await websocket.accept()
    battery = 90

    try:
        while True:
            # Wait up to 2 seconds for a command from the phone; otherwise send mock telemetry
            try:
                msg = await asyncio.wait_for(websocket.receive_json(), timeout=2.0)
                if msg.get("type") == "stop":
                    await websocket.send_json({"type": "ack", "status": "stopped"})
                else:
                    await websocket.send_json({"type": "ack", "received": msg})
            except asyncio.TimeoutError:
                battery = max(0, battery - 1)
                await websocket.send_json({"type": "telemetry", "battery": battery})
    except WebSocketDisconnect:
        print("milo_mobile disconnected")
