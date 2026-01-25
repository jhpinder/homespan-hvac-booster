# Daikin-Driven Booster Fan Behavior Specification

## Overview

This document describes the behavior of the ESP32 HVAC booster fan controller when integrated with the Daikin ONE thermostat API. The booster fans are secondary fans that help distribute conditioned air from the main Daikin HVAC system to supplementary zones.

## Daikin API Key Information

### Equipment Status Values

The Daikin API provides an `equipmentStatus` field that indicates the current HVAC equipment state:

| Value | Status | Description |
|-------|--------|-------------|
| 1 | **Cooling** | Compressor running in cooling mode |
| 2 | **Overcool for Dehumidification** | Cooling for humidity control |
| 3 | **Heating** | Heating system active |
| 4 | **Fan Only** | Blower running, no heating or cooling |
| 5 | **Idle** | System idle, no blower running |

### Mode Values

The `mode` field indicates the thermostat's target mode:

| Value | Mode |
|-------|------|
| 0 | Off |
| 1 | Heat |
| 2 | Cool |
| 3 | Auto |
| 4 | Emergency Heat |

### API Rate Limits

- **Minimum polling interval**: 3 minutes
- **Response delay**: Wait 15 seconds for changes to reflect
- **Maximum concurrent requests**: 3 HTTP requests
- **Rate limit response**: HTTP 429 (Too Many Requests)

## Booster Fan Behavior Logic

The booster fan controller tracks the **last active conditioning mode** (heating or cooling) and uses this along with the current equipment status to determine fan behavior.

### State Variables

1. **`lastConditioningMode`**: Tracks the last active heating/cooling mode
   - `HEATING` - Last active conditioning was heating
   - `COOLING` - Last active conditioning was cooling
   - `NONE` - No conditioning has occurred yet

2. **`boosterMode`**: The current booster fan operational mode
   - `OFF` - Fans off
   - `HEATING` - Fans configured for heating airflow
   - `COOLING` - Fans configured for cooling airflow

3. **`boosterSpeed`**: Fan speed (0-100%)

### Behavior Rules

#### Rule 1: Active Cooling (equipmentStatus = 1 or 2)
When the Daikin is actively cooling:
- Set `lastConditioningMode = COOLING`
- Set `boosterMode = COOLING`
- Set `boosterSpeed` based on temperature delta

#### Rule 2: Fan Only After Cooling (equipmentStatus = 4, lastConditioningMode = COOLING)
When the Daikin blower is running but not actively cooling, and cooling was the last conditioning mode:
- Keep `boosterMode = COOLING`
- **Run booster fans** to distribute remaining cool air in ducts
- Set `boosterSpeed` based on temperature delta

#### Rule 3: Active Heating (equipmentStatus = 3)
When the Daikin is actively heating:
- Set `lastConditioningMode = HEATING`
- Set `boosterMode = HEATING`
- Set `boosterSpeed` based on temperature delta

#### Rule 4: Fan Only After Heating (equipmentStatus = 4, lastConditioningMode = HEATING)
When the Daikin blower is running but not actively heating, and heating was the last conditioning mode:
- Set `boosterMode = HEATING`
- **Set boosterSpeed = 0** (do not run fans)
- Reason: Heating cycles leave residual heat that could cause uncomfortable hot air distribution without active heating

#### Rule 5: Heating Mode But Idle (equipmentStatus = 5, mode = 1 or 4)
When the system is in heating mode but idle:
- Set `boosterMode = HEATING`
- Set `boosterSpeed = 0`
- Ready to start when heating becomes active

#### Rule 6: Cooling Mode But Idle (equipmentStatus = 5, mode = 2 or 3)
When the system is in cooling mode but idle:
- Set `boosterMode = COOLING`
- Set `boosterSpeed = 0`
- Ready to start when cooling becomes active

#### Rule 7: System Off (mode = 0 or equipmentStatus = 5 with mode = 0)
When the Daikin system is off:
- Set `boosterMode = OFF`
- Set `boosterSpeed = 0`

## Complete State Transition Table

| equipmentStatus | mode | lastConditioningMode | boosterMode | boosterSpeed | Description |
|-----------------|------|----------------------|-------------|--------------|-------------|
| 1 (cool) | 2,3 | → COOLING | COOLING | Temp-based | Active cooling - run fans |
| 2 (dehum) | 2,3 | → COOLING | COOLING | Temp-based | Dehumidifying - run fans |
| 3 (heat) | 1,3,4 | → HEATING | HEATING | Temp-based | Active heating - run fans |
| 4 (fan) | 2,3 | COOLING | COOLING | Temp-based | Fan after cool - run fans |
| 4 (fan) | 1,3,4 | HEATING | HEATING | 0 | Fan after heat - fans off |
| 4 (fan) | 0 | any | OFF | 0 | Mode off - fans off |
| 5 (idle) | 2,3 | any | COOLING | 0 | Idle in cool - ready |
| 5 (idle) | 1,3,4 | any | HEATING | 0 | Idle in heat - ready |
| 5 (idle) | 0 | any | OFF | 0 | System off |

## Temperature-Based Speed Calculation

When booster fans are active, speed is calculated based on temperature delta from setpoint:

### Cooling Mode Speed
```
speed = map(currentTemp, setpoint, setpoint + maxCoolingDelta, minSpeed, 100)
speed = constrain(speed, minSpeed, 100)
```

### Heating Mode Speed
```
speed = map(currentTemp, setpoint, setpoint - maxHeatingDelta, minSpeed, 100)
speed = constrain(speed, minSpeed, 100)
```

### Default Parameters
- `maxCoolingTempDelta`: 6.8°C (12°F)
- `maxHeatingTempDelta`: 5.0°C (9°F)
- `minimumFanSpeed`: 14%

## Polling Strategy

Given the 3-minute rate limit:
1. Poll Daikin API every 3 minutes (180 seconds)
2. Cache the last known `equipmentStatus` and `mode`
3. Local thermostat temperature readings continue at 5-second intervals
4. Fan speed adjustments based on local temperature are independent of API polling

## Error Handling

| Scenario | Behavior |
|----------|----------|
| API timeout | Maintain last known state |
| HTTP 429 (rate limit) | Back off, retry after 3 minutes |
| HTTP 401/403 | Re-authenticate with token endpoint |
| Device offline | Maintain last known state |
| Network failure | Fall back to local-only mode |

## Implementation Notes

1. **Token Refresh**: Access tokens expire - monitor `accessTokenExpiresIn` and refresh proactively
2. **Startup**: On boot, assume `lastConditioningMode = NONE` until first API response
3. **Mode Transitions**: When `equipmentStatus` changes from active heating/cooling to fan-only (4), immediately update fan behavior
4. **WiFi Reconnection**: Re-authenticate and poll on WiFi reconnection

## Sequence Diagrams

### Cooling Cycle
```
Daikin: equipmentStatus=1 (cooling)
    → Booster: mode=COOLING, speed=calculated

Daikin: equipmentStatus=4 (fan only)
    → Booster: mode=COOLING, speed=calculated (continue cooling distribution)

Daikin: equipmentStatus=5 (idle)
    → Booster: mode=COOLING, speed=0 (stop)
```

### Heating Cycle
```
Daikin: equipmentStatus=3 (heating)
    → Booster: mode=HEATING, speed=calculated

Daikin: equipmentStatus=4 (fan only)
    → Booster: mode=HEATING, speed=0 (stop - avoid stale hot air)

Daikin: equipmentStatus=5 (idle)
    → Booster: mode=HEATING, speed=0 (stop)
```

## Detailed Behavior Tables

### Table 1: Equipment Status Interpretation

| equipmentStatus | Name | Meaning | Fan Running? | Active Conditioning? |
|-----------------|------|---------|--------------|---------------------|
| 1 | Cooling | Compressor + blower running, cooling | Yes | Yes (Cool) |
| 2 | Overcool | Dehumidification cycle | Yes | Yes (Cool) |
| 3 | Heating | Heating system + blower running | Yes | Yes (Heat) |
| 4 | Fan Only | Blower running, no conditioning | Yes | No |
| 5 | Idle | System completely idle | No | No |

### Table 2: Mode Interpretation

| mode | Name | Description |
|------|------|-------------|
| 0 | Off | System turned off |
| 1 | Heat | Heating mode |
| 2 | Cool | Cooling mode |
| 3 | Auto | Automatic heat/cool |
| 4 | Emergency Heat | Emergency heating |

### Table 3: Booster Fan Behavior Matrix

This table shows all possible combinations and the resulting booster behavior:

| equipmentStatus | daikinMode | lastConditioningMode | → boosterMode | → boosterSpeed | Rationale |
|-----------------|------------|----------------------|---------------|----------------|-----------|
| 1 (cool) | 2 (cool) | → COOLING | COOLING | Calculated | Active cooling, distribute cold air |
| 1 (cool) | 3 (auto) | → COOLING | COOLING | Calculated | Active cooling in auto mode |
| 2 (dehum) | 2 (cool) | → COOLING | COOLING | Calculated | Dehumidifying = cooling |
| 2 (dehum) | 3 (auto) | → COOLING | COOLING | Calculated | Dehumidifying in auto mode |
| 3 (heat) | 1 (heat) | → HEATING | HEATING | Calculated | Active heating |
| 3 (heat) | 3 (auto) | → HEATING | HEATING | Calculated | Active heating in auto mode |
| 3 (heat) | 4 (emheat) | → HEATING | HEATING | Calculated | Emergency heating |
| 4 (fan) | 2 (cool) | COOLING | COOLING | Calculated | Fan after cool - distribute remaining |
| 4 (fan) | 3 (auto) | COOLING | COOLING | Calculated | Fan after cool in auto |
| 4 (fan) | 1 (heat) | HEATING | HEATING | **0** | Fan after heat - stop fans |
| 4 (fan) | 3 (auto) | HEATING | HEATING | **0** | Fan after heat in auto - stop |
| 4 (fan) | 4 (emheat) | HEATING | HEATING | **0** | Fan after emheat - stop |
| 4 (fan) | 0 (off) | any | OFF | 0 | Mode off |
| 5 (idle) | 2 (cool) | any | COOLING | 0 | Ready for cooling |
| 5 (idle) | 3 (auto) | any | COOLING | 0 | Ready in auto (favor cooling) |
| 5 (idle) | 1 (heat) | any | HEATING | 0 | Ready for heating |
| 5 (idle) | 4 (emheat) | any | HEATING | 0 | Ready for emheat |
| 5 (idle) | 0 (off) | any | OFF | 0 | System off |

### Table 4: Speed Calculation Formulas

| Condition | Formula | Range |
|-----------|---------|-------|
| Active Cooling | `map(currentTemp, setpoint, setpoint + 6.8°C, 14%, 100%)` | 14-100% |
| Active Heating | `map(currentTemp, setpoint, setpoint - 5.0°C, 14%, 100%)` | 14-100% |
| Fan Only (after cool) | Same as active cooling | 14-100% |
| Fan Only (after heat) | 0 | 0% |
| Idle | 0 | 0% |

### Table 5: API Rate Limit Compliance

| Limit | Value | Implementation |
|-------|-------|----------------|
| Min Poll Interval | 3 minutes | `daikinPollInterval = 180000` ms |
| Response Delay | 15 seconds | Wait before expecting changes |
| Max Concurrent Requests | 3 | Single-threaded polling |
| Rate Limit Response | HTTP 429 | Back off, maintain last state |

### Table 6: Error Handling Matrix

| Error Condition | HTTP Code | Action | State |
|-----------------|-----------|--------|-------|
| Rate Limited | 429 | Skip poll, retry next interval | Maintain last |
| Token Expired | 401 | Clear token, refresh next poll | Maintain last |
| Invalid API Key | 403 | Clear token, refresh next poll | Maintain last |
| Network Timeout | - | Skip poll | Maintain last |
| WiFi Disconnected | - | Skip poll | Maintain last |
| Parse Error | 200 | Log error, skip update | Maintain last |

### Table 7: HomeKit State Mapping

| Booster Mode | Current Heating/Cooling State | Target Heating/Cooling State |
|--------------|-------------------------------|------------------------------|
| OFF | OFF (0) | OFF (0) |
| HEATING (active) | HEATING (1) | HEATING (1) |
| HEATING (idle) | OFF (0) | HEATING (1) |
| COOLING (active) | COOLING (2) | COOLING (2) |
| COOLING (fan only) | COOLING (2) | COOLING (2) |
