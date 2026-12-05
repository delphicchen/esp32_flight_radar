#pragma once
// 電腦上沒有 I2C:sensors_i2c.h 只需要這個介面的形狀。sens_i2c 在 sim/board_sdl.yaml
// 是 nullptr,probe() 會回報 NO BUS,不會真的呼叫到這裡。
#include <cstddef>
#include <cstdint>
namespace esphome {
namespace i2c {
enum ErrorCode { ERROR_OK = 0, ERROR_INVALID_ARGUMENT = 1, ERROR_NOT_ACKNOWLEDGED = 2, ERROR_TIMEOUT = 3 };
class I2CBus {
 public:
  virtual ~I2CBus() = default;
  virtual ErrorCode write_readv(uint8_t address, const uint8_t *write_buffer, size_t write_count,
                                uint8_t *read_buffer, size_t read_count) = 0;
};
}  // namespace i2c
}  // namespace esphome
