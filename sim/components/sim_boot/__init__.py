# 電腦模擬器專用(PLAN_SIM.md):開機時在 core 的 on_boot(-100)之前呼叫 sim_boot()(sim/sim_host.h),
# 讓腳本時間 0 的 set 像存好的設定一樣被 core 讀到。
# 不能用 esphome: on_boot —— packages 合併 dict 時會把 core 那組的 priority 一起改掉。
import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.const import CONF_ID

sim_boot_ns = cg.esphome_ns.namespace("sim_boot")
SimBoot = sim_boot_ns.class_("SimBoot", cg.Component)

CONFIG_SCHEMA = cv.Schema({cv.GenerateID(): cv.declare_id(SimBoot)}).extend(cv.COMPONENT_SCHEMA)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
