"""Header-only helper: builds the EG4 per-pack CAN answer (0x405). Used by packages/custom/yambms_eg4_can.yaml."""

import esphome.config_validation as cv

CONFIG_SCHEMA = cv.Schema({})


async def to_code(config):
    pass
