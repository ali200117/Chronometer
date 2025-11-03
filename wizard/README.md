📋 Project Overview

A real-time chronometer (stopwatch) implementation on STM32F767ZI microcontroller with web interface and network connectivity.
🎯 Features

    Chronometer Functionality: Start/stop with single button control

    Visual Feedback: LED indicator for active timing

    Serial Output: Real-time time display via UART (115200 baud)

    Web Interface: HTTP server with JSON API and auto-updating web page

    Network Ready: Ethernet connectivity with proper IP subnetting

    Debounced Input: Reliable button press detection with 200ms debounce

🛠️ Hardware Requirements

    STM32F767ZI Nucleo board

    Push button (connected to PF5)

    LED (connected to PF10)

    Ethernet connection

    Breadboard and jumper wires

📁 Project Structure
text

chronometer-project/
├── Core/
│   ├── Src/
│   │   └── main.c              # Main application code
│   └── Inc/
│       └── main.h
├── mongoose/
│   └── mongoose_glue.h         # Mongoose network configuration
└── Drivers/                    # STM32 HAL drivers

🔧 Key Components
GPIO Configuration

    Button: PF5 with external interrupt on rising edge

    LED: PF10 as push-pull output for status indication

    Debounce: 200ms software debouncing

Timing System

    System Clock: 216 MHz configuration

    Time Base: 1ms system tick timer (TIM6)

    Update Rate: 10ms during active timing

Network Setup

    IP Address: 192.168.0.130 (configurable in mongoose_glue.h)

    Web Server: Mongoose HTTP server on port 80

    API Endpoint: /status returns JSON data

🌐 Web Interface

Access the chronometer web interface at: http://192.168.0.130

Endpoints:

    GET / - HTML page with auto-updating display

    GET /status - JSON API returning {"state":0/1, "elapsed":time_ms}

📊 Network Architecture
text

Subnet: 192.168.0.128/25
├── Sensor Network: 192.168.0.128/27     (MCU: 192.168.0.130)
├── Server Network: 192.168.0.160/29     (Server: 192.168.0.162)
└── Management Network: 192.168.0.168/29 (Admin: 192.168.0.170)

🚀 Getting Started
1. Hardware Setup
c

// Button: PF5 with pull-down resistor
// LED: PF10 with current-limiting resistor
// Ethernet: Connected via RMII interface

2. Software Configuration
c

// Configure in mongoose_glue.h:
#define MG_TCPIP_IP MG_IPV4(192, 168, 0, 10)
#define MG_TCPIP_GW MG_IPV4(192, 168, 0, 1)
#define MG_TCPIP_MASK MG_IPV4(255, 255, 255, 0)

3. Build and Flash

    Open project in STM32CubeIDE

    Build project (Ctrl+B)

    Flash to STM32F767ZI board

4. Testing

    Open serial terminal (115200 baud)

    Press button to start/stop chronometer

    Access http://192.168.0.130 in web browser

    Verify LED indicates timing state

📈 Expected Output
Serial Terminal
text

Counting... Press button to stop
Time: 10 ms
Time: 20 ms
...
Time: 980 ms
Elapsed time: 1000 ms
Press button to start

Web Interface
json

{"state":1, "elapsed":157}

🔍 Key Code Sections
Main Chronometer Logic
c

// State machine for start/stop functionality
if (state == 0) {
    // Start timing
    startTime = HAL_GetTick();
    state = 1;
} else {
    // Stop timing and display result
    uint32_t elapsed = HAL_GetTick() - startTime;
    state = 0;
}

Web Handler
c

// JSON API endpoint
sprintf(body, "{\"state\":%d,\"elapsed\":%lu}", state, elapsed);
mg_http_reply(c, 200, "Content-Type: application/json\r\n", "%s", body);