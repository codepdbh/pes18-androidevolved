#pragma once
namespace pes18::android {
void ApplyBigCores();                // al arrancar, antes de que el juego cree sus hilos
void BackgroundThread();  // compilar pipelines, limpiar
void HeavyThread(const char *name);  // desde el propio hilo: el del juego y el de dibujo
}  // namespace pes18::android
