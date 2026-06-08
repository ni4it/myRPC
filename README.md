# myRPC — собственный механизм удалённого вызова команд

`myRPC` — учебный механизм удалённого выполнения BASH-команд поверх
сокетов. Состоит из двух программ:

- **myRPC-client** — консольная утилита, отправляющая команду серверу;
- **myRPC-server** — программа-демон, выполняющая команду в отдельном
  процессе после проверки пользователя по «белому списку».

Транспорт — сокеты `AF_INET` потокового (TCP) или датаграмного (UDP)
типа. Протокол — JSON.

## Структура репозитория

```
myRPC/
├── common/              общий код (протокол, разбор конфигов)
│   ├── proto.{c,h}      JSON-протокол и транспорт
│   └── config.{c,h}     разбор myRPC.conf и users.conf
├── myRPC-client/        консольный клиент
│   ├── src/             исходный код
│   ├── debian/          файлы сборки deb-пакета
│   ├── Makefile
│   └── README.md
├── myRPC-server/        демон-сервер
│   ├── src/             исходный код
│   ├── config/          конфиги по умолчанию + systemd unit
│   ├── debian/          файлы сборки deb-пакета
│   ├── Makefile
│   └── README.md
├── diagrams/            диаграммы (SVG)
├── docs/                методология разработки
├── scripts/             скрипты сборки и тестов
├── ci/                  вспомогательные файлы CI
├── .gitlab-ci.yml       пайплайн CI/CD
├── Makefile             сборка всех модулей
└── README.md
```

## Протокол (JSON)

Запрос клиента:

```json
{"login":"имя_пользователя","command":"команда bash"}
```

Ответ сервера:

```json
{"code":0,"result":"данные stdout"}
{"code":1,"result":"данные stderr или описание ошибки"}
```

`code = 0` — успех (в `result` — stdout); `code = 1` — ошибка
(в `result` — stderr). Специальные символы (кавычки, управляющие
символы) экранируются при кодировании JSON.

## Сборка

```sh
make all      # собрать клиент и сервер
make deb      # собрать deb-пакеты (попадают в ./packages)
make clean    # очистить дерево до исходного состояния
```

## Быстрый запуск

```sh
# на сервере
sudo dpkg -i packages/myrpc-server_1.0.0_amd64.deb
echo "$USER" | sudo tee -a /etc/myRPC/users.conf
sudo systemctl restart myRPC-server

# на клиенте
sudo dpkg -i packages/myrpc-client_1.0.0_amd64.deb
myRPC-client -c 'uname -a' -h <ip_сервера> -p 1234 -s
```

## Ветвление (Git Flow)

Каждая новая функция разрабатывается в отдельной ветке
`feature/<имя>` от `develop`; релизы — в `release/<версия>`;
исправления — `hotfix/<имя>`. Ветки `master` и `develop` —
постоянные. См. `docs/methodology.md`.

## Лицензия / оформление кода

Исходники оформлены по
[GNU Coding Standards](https://www.gnu.org/prep/standards/html_node/Writing-C.html)
(стиль отступов GNU, имена в нижнем регистре с подчёркиванием,
комментарии в формате `/* ... */`).
