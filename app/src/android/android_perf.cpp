// Reparto de nucleos en telefonos. Adaptado de nfsmw-android (codepdbh).
//
// En la Switch el juego tiene tres nucleos enteros a reloj fijo. Un telefono mezcla nucleos grandes y pequenos y el
// planificador juzga cada hilo por su carga reciente: el hilo del juego y el de dibujo se esperan uno al otro, parecen
// medio parados y acaban en un nucleo pequeno a poco reloj: un fotograma perdido cada vez.
//
// Con cuatro nucleos rapidos o mas (Snapdragon 665, 8 Elite, Dimensity, Exynos 4+4...) todo el proceso se queda en ellos.
// Con dos o tres (2+6: Helio G, Snapdragon 695, Dimensity 700), encerrar ahi todos los hilos seria peor: solo se fijan
// los hilos pesados (el del juego y el de dibujo), y el resto lo reparte el sistema.
#include "android/android_perf.h"

#include <sched.h>
#include <sys/resource.h>
#include <unistd.h>

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include <rex/cvar.h>
#include <rex/logging.h>

REXCVAR_DEFINE_BOOL(pes18_android_big_cores, true, "PES18/Android",
                    "El juego solo usa los nucleos rapidos (al menos el 70 % de lo que rinde el mas rapido); false: los "
                    "que decida el sistema")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);

namespace pes18::android {
namespace {

// Lo que rinde el nucleo: su cpu_capacity (0-1024) y, si el nucleo del sistema no la da, su reloj maximo. El reloj solo no
// basta: en un Snapdragon 665 los pequenos llegan a 1,8 GHz y los grandes a 2,0, pero rinden casi la mitad. 0: desconocido.
long ReadNumber(int cpu, const char *name) {
  long value = 0;
  std::ifstream f("/sys/devices/system/cpu/cpu" + std::to_string(cpu) + "/" + name);
  return (f >> value) ? value : 0;
}
long Speed(int cpu, bool capacity) { return ReadNumber(cpu, capacity ? "cpu_capacity" : "cpufreq/cpuinfo_max_freq"); }

struct Cores {
  cpu_set_t fast;
  int count = 0, total = 0;
  long max_khz = 0;
  std::string list;
};

const Cores &Find() {
  static const Cores cores = [] {
    Cores c;
    CPU_ZERO(&c.fast);
    c.total = int(sysconf(_SC_NPROCESSORS_CONF));
    if (c.total <= 1 || c.total > CPU_SETSIZE)
      return c;
    std::vector<long> clocks(size_t(c.total), 0);
    bool capacity = true;
    for (int cpu = 0; cpu < c.total; ++cpu) {
      capacity = capacity && Speed(cpu, true) > 0;
      c.max_khz = std::max(c.max_khz, Speed(cpu, false));
    }
    long best = 0;
    for (int cpu = 0; cpu < c.total; ++cpu)
      best = std::max(best, clocks[size_t(cpu)] = Speed(cpu, capacity));
    for (int cpu = 0; cpu < c.total && best > 0; ++cpu) {
      if (clocks[size_t(cpu)] * 10 < best * 7)
        continue;
      CPU_SET(cpu, &c.fast);
      ++c.count;
      c.list += (c.list.empty() ? "" : ",") + std::to_string(cpu);
    }
    return c;
  }();
  return cores;
}

}  // namespace

void ApplyBigCores() {
  if (!REXCVAR_GET(pes18_android_big_cores))
    return;
  const Cores &c = Find();
  if (c.count == 0 || c.count == c.total) {
    REXLOG_INFO("[android] {} nucleos sin grupo lento conocido: afinidad sin cambios", c.total);
    return;
  }
  if (c.count < 4) {
    REXLOG_INFO("[android] {} nucleos rapidos de {} ({}): solo los hilos pesados se quedan en ellos", c.count, c.total,
                c.list);
    return;
  }
  // Los hilos que ya existen; los que se creen despues heredan la mascara de quien los crea.
  int threads = 0;
  std::error_code ec;
  for (const auto &task : std::filesystem::directory_iterator("/proc/self/task", ec)) {
    const pid_t tid = pid_t(std::strtol(task.path().filename().c_str(), nullptr, 10));
    if (tid > 0 && sched_setaffinity(tid, sizeof(c.fast), &c.fast) == 0)
      ++threads;
  }
  REXLOG_INFO("[android] juego en los nucleos {} de {} (hasta {} MHz); {} hilos movidos", c.list, c.total,
              c.max_khz / 1000, threads);
}

void HeavyThread(const char *name) {
  // Prioridad de pantalla: la que usa el hilo de dibujo de las propias aplicaciones. Android puede negarla.
  setpriority(PRIO_PROCESS, 0, -8);
  if (!REXCVAR_GET(pes18_android_big_cores))
    return;
  const Cores &c = Find();
  if (c.count >= 2 && c.count < 4 && sched_setaffinity(0, sizeof(c.fast), &c.fast) == 0)
    REXLOG_INFO("[android] hilo '{}' en los nucleos rapidos {}", name, c.list);
}

void BackgroundThread() {
  // Compilar pipelines y limpiar: en cualquier nucleo (los pequenos estan libres) y sin quitarle tiempo al juego.
  const int total = int(sysconf(_SC_NPROCESSORS_CONF));
  cpu_set_t all;
  CPU_ZERO(&all);
  for (int cpu = 0; cpu < total && cpu < CPU_SETSIZE; ++cpu)
    CPU_SET(cpu, &all);
  sched_setaffinity(0, sizeof(all), &all);
  setpriority(PRIO_PROCESS, 0, 5);
}

}  // namespace pes18::android
