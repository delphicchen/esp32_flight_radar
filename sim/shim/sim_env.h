#pragma once
// 模擬器的檔案位置:預設相對於執行時的目錄(tools/sim.sh 會先 cd 到專案根目錄)
//   SIM_STATE  maps 分割區等「機器內部」的狀態      預設 sim/state
//   SIM_REC    HTTP 錄製 / 重播的回應                預設 sim/rec
//   SIM_OUT    截圖與錄影                            預設 sim/out
#include <cstdlib>
#include <string>
#include <sys/stat.h>

inline const std::string &sim_mkdirs(const std::string &d) {   // mkdir -p
  for (size_t i = 1; i <= d.size(); i++)
    if (i == d.size() || d[i] == '/') mkdir(d.substr(0, i).c_str(), 0755);
  return d;
}
inline std::string sim_dir(const char *env, const char *def) {
  const char *v = getenv(env);
  return sim_mkdirs((v && *v) ? v : def);
}
