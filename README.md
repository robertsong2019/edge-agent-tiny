# 🧠 edge-agent-tiny

> AI Agent framework that fits on a microcontroller. No, seriously.

A **<500 line** AI agent runtime designed for edge/embedded environments (Raspberry Pi Pico, ESP32, or any device with ~256KB RAM and WiFi).

## Why?

Most AI agent frameworks need Node.js, Python, or Docker. This one needs nothing but a C compiler and a WiFi module. It implements the core Agent loop — **Observe → Think → Act** — in bare metal C, communicating with lightweight LLM APIs.

## Architecture

```
┌─────────────────────────────────┐
│         edge-agent-tiny         │
├─────────────────────────────────┤
│  Sensor Layer   │  Actuator     │
│  (GPIO/ADC/I2C) │  (GPIO/PWM)   │
├─────────────────────────────────┤
│        Agent Core Loop          │
│  ┌─────┐  ┌──────┐  ┌────┐    │
│  │ Observe│→│ Think │→│ Act │    │
│  └─────┘  └──────┘  └────┘    │
│       ↑         │              │
│       └─────────┘ feedback     │
├─────────────────────────────────┤
│     LLM Interface (HTTP/WS)    │
│     Works with any OpenAI-     │
│     compatible API endpoint    │
└─────────────────────────────────┘
```

## Agent Patterns Included

| Pattern | Lines | Description |
|---------|-------|-------------|
| **Reactive** | ~50 | Sensor → API call → Action (simplest) |
| **Reflective** | ~100 | Adds self-evaluation step |
| **Tool-Use** | ~200 | Register tools the agent can call |
| **Multi-Agent** | ~300 | Cooperative agents via message passing |

## Quick Start (Simulation Mode)

```bash
# Run the simulator (no hardware needed)
make sim
./build/edge-agent-sim

# With a real API
OPENAI_API_KEY=sk-... OPENAI_BASE_URL=https://api.openai.com/v1 ./build/edge-agent-sim
```

## Example: Smart Plant Monitor

```c
#include "agent.h"

int main() {
    agent_t* agent = agent_create("plant-monitor");
    
    // Register sensors as tools
    agent_register_tool(agent, "read_moisture", sensor_moisture_read);
    agent_register_tool(agent, "read_light", sensor_light_read);
    
    // Register actuators
    agent_register_tool(agent, "water_plant", actuator_water);
    agent_register_tool(agent, "toggle_grow_light", actuator_light);
    
    // Set personality / system prompt (fits in <1KB!)
    agent_set_prompt(agent, 
        "You are a plant care agent. Check moisture and light. "
        "Water if dry (<30%). Turn on light if dark. Be conservative.");
    
    // Run agent loop (observe → think → act, every 60s)
    agent_run(agent, 60000);
    
    return 0;
}
```

## Memory Constraints

- **Agent state:** ~4KB (tool registry + conversation window)
- **HTTP buffer:** ~8KB (one API request/response)
- **System prompt:** ~1KB
- **Conversation window:** Last 3 turns only (sliding)
- **Total RAM:** ~16KB working set

## Philosophy

1. **Small is beautiful** — Every line counts when you have 256KB RAM
2. **Offline-first** — Graceful degradation when WiFi drops
3. **Safe defaults** — Agents can't brick your hardware (actuator limits built-in)
4. **Unix philosophy** — Do one thing well: run an agent loop on metal

## Status

🧪 **Experimental** — Currently simulation mode only. ESP32 port in progress.

## License

MIT
