# Installing YamBMS on the live board

Until the relay is in: **pressing RSD does not shut down the batteries.** Use the packs' own breakers.

## 1. Files into Home Assistant (nothing changes yet)
1. ESPHome Builder: New device, any name, then replace its whole YAML with `builder/yambms.yaml` from this repo.
2. ESPHome Builder > Secrets: keep `api_key` as it is. Add a web page username and password. The names must match the `!secret` names in the YAML.
3. On the new card choose Validate. Keep the old card: it is the way back.

## 2. Make it safe
1. Predbat: `switch.predbat_set_read_only` on, `automation.predbat_charge_limit_to_inverter_full_101` off.
2. Inverter to standby: `switch.flexboss21_1_power_on_standby_off` off.
3. **Unplug CAN and RS485 from the board.** The new firmware talks on both. With pack 1 still master, two devices would talk over each other.

## 3. Flash
1. New card > Install > Wirelessly.
2. The buzzer will sound about 2 minutes after the start: no packs yet. That is normal.
3. In Home Assistant, on the YamBMS device: **Inverter brand = EG4**. Nothing is sent on CAN until then.

## 4. Pack 1
1. Unplug the inverter's battery cable from pack 1.
2. ID switches 1, 3 and 4 OFF; 2, 5 and 6 ON (ID 13, check against EG4's table). BMS off and on. Packs 2-12 stay as they are.

## 5. RS485
1. Board to the battery link, pins 7/8, same A and B as before.
2. 120 ohm at both ends of the chain: the board's RS485 jumper on if the board is at one end, the terminator plug at the other.
3. Wait for **12 packs combined**. Check that EG4 01 to EG4 12 match the packs' own voltages. Then press **Pack guard reset**.

**Stop here if fewer than 12 show.**

## 6. CAN
1. Inverter's battery port pins 4/5 to the board's CAN, same H and L as before. No battery on that cable any more.
2. Everything off: about 60 ohm between CAN-H and CAN-L. About 120 means the board's CAN jumper is still off.
3. Inverter battery brand stays **1: EG4 Advanced**. The inverter should show the battery and no communication fault.
4. The CAN light should flicker. Solid green means the inverter doesn't hear the board.

## 7. Back to work
1. Check in YamBMS: requested charge voltage about 55.2 V, sensible charge and discharge current, 12 packs, SOC right.
2. Limit the inverter's charge current to about 50 A. Leave standby.
3. Watch it for 15 minutes, then raise the charge current in steps. Watch for CAN trouble near 200 A.
4. Last: Predbat automation on, read-only off.

## Not today
- Shunt data wire: leave IO1 empty until the isolator is here. YamBMS uses the packs' own readings.
- If Home Assistant offers to delete statistics or old entities of `yambms`, say no.

## Way back
Standby, unplug CAN and RS485 from the board, install the old card, pack 1 back to ID 1 (only switch 1 OFF), BMS off and on, inverter cable back in pack 1.
