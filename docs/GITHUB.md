# Как выложить проект на GitHub и добавить преподавателя

## 1. Один раз: установить Git и войти в GitHub

* Windows: https://git-scm.com/download/win (все настройки по умолчанию). Linux: `sudo apt install git`.
* Зарегистрируйтесь на https://github.com.
* Представьтесь Git (один раз на компьютере):

```bash
git config --global user.name  "Иван Иванов"
git config --global user.email "ivan@example.com"    # e-mail как в GitHub
```

## 2. Создать пустой репозиторий на GitHub

1. https://github.com/new
2. **Repository name:** `heat-exchanger-designer`
3. **Private** (если репозиторий закрытый — потом добавим преподавателя) или Public.
4. **Не** ставьте галочки «Add a README», «.gitignore», «license» — они уже есть в проекте.
5. **Create repository**. Скопируйте адрес вида `https://github.com/<ваш-логин>/heat-exchanger-designer.git`.

## 3. Загрузить проект

Распакуйте архив `heat-exchanger-designer.zip`. В архиве уже есть папка `.git` с историей коммитов
(разработка по этапам). Откройте терминал (Windows: правый клик в папке → *Open Git Bash here*):

```bash
cd heat-exchanger-designer
git remote add origin https://github.com/<ваш-логин>/heat-exchanger-designer.git
git branch -M main
git push -u origin main
```

При первом `push` откроется окно входа в GitHub — войдите через браузер.

> Если папка `.git` не распаковалась (скрытая), начните историю заново:
> `git init -b main && git add . && git commit -m "Проектный расчёт кожухотрубного теплообменника"`, затем команды выше.

## 4. Добавить преподавателя (для приватного репозитория)

**Settings → Collaborators → Add people** → логин или e-mail преподавателя → **Add to repository**.
Преподаватель получит приглашение на почту.

## 5. Работа в команде

Каждый участник: принять приглашение в репозиторий, затем

```bash
git clone https://github.com/<логин-владельца>/heat-exchanger-designer.git
cd heat-exchanger-designer
git checkout -b feature/моя-задача        # своя ветка
# ... правки ...
git add .
git commit -m "Добавил ... "
git push -u origin feature/моя-задача
```

На GitHub появится кнопка **Compare & pull request** → создать Pull Request → коллега проверяет → **Merge**.
Обновить свою копию: `git checkout main && git pull`.

Полезно разбить работу по веткам, как в истории проекта: `core` (ядро расчёта), `db` (схема и справочники),
`gui` (интерфейс), `openmp-bench` (замеры), `docs` (отчёт и презентация).

## 6. Автоматическая сборка (GitHub Actions)

В проекте есть `.github/workflows/build.yml`: при каждом `push` GitHub сам собирает ядро, прогоняет
84 теста и собирает Qt-приложение под Qt 5 и Qt 6. Результат — вкладка **Actions** (зелёная галочка
рядом с коммитом). Это удобно показать на защите как подтверждение, что проект собирается «с нуля».
