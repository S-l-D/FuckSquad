# FuckSquad
Тестирование возможности контрибьюции
---
## Структура репозитория проекта:
- Algorithm - директория с реализацией алгоритма Тетрис
- Application - директория подключения всех модулей
- DataBase - директория с реализацией базы данных
- Doc - документация + место под литературу по алгоритму
- GUI - директория с реализацией графического интерфейса
- InOut - директория с парсером входных файлов и возможными модулями для файлов output
- Setup - директория с входными файлами
- Test - директория с тестами
---

# Сборка
В проекте иерархический CMakeLists, находится в стадии активной разработки. Полноценная версия в будущих коммитах
## На данный момент есть список таргетов:
- собрать нинзя - ```cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug```
- релизная ```cmake -B build-release -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=clang++```
- под сервак ```cmake -B build -DCMAKE_C_FLAGS="-march=ivybridge" -DCMAKE_CXX_FLAGS="-march=ivybridge" -DCMAKE_CXX_COMPILER=clang++```
- **build_debug** сборка проекта в режиме DEBUG 
    Запуск: ```cmake --build build --target build_debug```
- **build_release** сборка проекта в режиме RELEASE
    Запуск: ```cmake --build build --target build_release```
- **doxygen** автоматическое создание документации в папке doc
    Запуск: ```cmake --build build --target doxygen```
- **lint** автоформатирование/выравнивание
    Запуск: ```cmake --build build --target lint```