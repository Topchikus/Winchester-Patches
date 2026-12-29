# Winchester Patches

Пакеты для Project Winchester. [Скачать выпуск 0.1.3](https://github.com/Topchikus/Winchester-Patches/releases/tag/v0.1.3).

| Игра | Основа | Сборка Steam | Пакет |
|---|---|---|---|
| Life is Strange (2015) | [Enhanced v7.1.1 Beta, Topchikus](https://github.com/Topchikus/Life-is-Strange-Enhanced/releases/tag/v7.1.1) | 2304417, DX9 | [Winchester-LiS-0.1.3.zip](https://github.com/Topchikus/Winchester-Patches/releases/download/v0.1.3/Winchester-LiS-0.1.3.zip) |
| Darksiders II Deathinitive Edition | [DS2Fix 1.1.0, Salijoghli](https://github.com/Salijoghli/DS2Fix/releases/tag/v1.1.0) | 852291, стандартная ветка | [Winchester-DS2-0.1.3.zip](https://github.com/Topchikus/Winchester-Patches/releases/download/v0.1.3/Winchester-DS2-0.1.3.zip) |
| Resident Evil 5 | [RE5Fix 1.0.5, Lyall](https://codeberg.org/Lyall/RE5Fix/releases/tag/1.0.5) | 11465250, DX9 1.0.0.129 | [Winchester-RE5-0.1.3.zip](https://github.com/Topchikus/Winchester-Patches/releases/download/v0.1.3/Winchester-RE5-0.1.3.zip) |

Устанавливайте через Winchester 0.1.3 при закрытой игре. В DS2 и RE5 для панели требуется запущенный Winchester и оконный режим или окно без рамки. F2 открывает Winchester, F5 сохраняет настройки. В DS2 клавиша F10 открывает отдельное меню разработчика. Для RE5 используйте одиночную игру. Перед сетевой игрой удалите патч.

[Life is Strange](modules/lis/README.md) использует адаптер D3D9. В ней по F2 доступны настройка изображения с предпросмотром, ультраширокий режим и субтитры. Исправления файлов игры создаются локально. Изменения разрешения вступают в силу после перезапуска.

**Смена разрешения в DS2 и RE5 экспериментальная.** Выберите размер на вкладке «Экран», нажмите F5 и вернитесь к игре. По F2 проверьте фактический размер кадра. В DS2 смена режима откладывается на время загрузки и ещё 15 секунд. У RE5 размер окна может вернуться к прежнему значению, если игра не примет запрос. Тесты выполнены в отдельных процессах с устройством Direct3D 9 для RE5 и с имитацией игрового потока для DS2. Проверка в самих играх ещё нужна.

## Состав

В DS2 и RE5 модифицированный плагин находится в корне ZIP. Оригинальная версия сохранена в `original/` для переключателя «Настройки без перезапуска». Остальные файлы взяты из проверенных архивов авторов. Конфигурацию, горячие клавиши и резервные копии готовит лаунчер. Не распаковывайте ZIP поверх игры вручную. В этом репозитории нет лаунчера, исполняемых файлов игр, сохранений и пользовательских конфигураций.

## Сборка

В Windows с PowerShell 7, Git, Visual Studio с C++ x86/x64, Windows SDK, CMake и Ninja выполните `./build.ps1`. Скрипт загружает закреплённые версии upstream и собирает расширения DS2 и RE5. Для LiS выполните `./build-lis.ps1 -EnhancedSource C:\src\Life-is-Strange-Enhanced` с локальной копией указанной в таблице версии Enhanced. Для компиляции шейдера требуется fxc из Windows SDK. Готовые архивы и SHA-256 находятся в `dist/`. Контрольные суммы опубликованных архивов указаны в [SHA256SUMS.txt](SHA256SUMS.txt). Побайтовое совпадение при локальной пересборке зависит от компилятора, путей и даты.

Права на исходные проекты принадлежат их авторам. Для Enhanced действуют условия автора исходного проекта. Лицензии и уведомления DS2Fix и RE5Fix находятся в [licenses](licenses/) и в ZIP. Сборки Winchester поддерживаются отдельно от проектов авторов.
