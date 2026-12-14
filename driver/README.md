# Windows 11 x64

После сборки по [основной инструкции](../README.md) папка build_driver содержит SYS, INF, CAT, PDB, register.exe и неподписанный OBS-Virtual-Mic.cab. Проверка Inf2Cat не подписывает драйвер. Установка требует PowerShell от администратора и закрытого OBS. Команды запускаются из корня проекта.

## Обычная установка

Для [подачи на аттестацию](https://learn.microsoft.com/en-us/windows-hardware/drivers/dashboard/code-signing-attestation) подпишите CAB сертификатом EV и отправьте в Microsoft Partner Center. Аттестация предназначена для тестирования. Для публичного выпуска используйте [программу совместимости и HLK](https://learn.microsoft.com/en-us/windows-hardware/drivers/dashboard/driver-signing-offerings).

Замените SYS, INF и CAT в build_driver на полученные от Microsoft файлы. Сохраните register.exe. Повторная сборка перезапишет подписанный пакет.

~~~powershell
.\driver\install.ps1
~~~

Скрипт проверяет подпись каталога, создаёт ROOT\OBSVirtualMic через SetupAPI либо обновляет существующий экземпляр, проверяет появление входа и устанавливает DLL с переводами в ProgramData\obs-studio\plugins. Если Windows запросила перезагрузку, проверьте вход после неё. При ошибке регистрации смотрите журнал Windows\INF\setupapi.dev.log.

## Локальный тест

Только для изолированной тестовой машины с уже активным [тестовым режимом](https://learn.microsoft.com/en-us/windows-hardware/drivers/install/the-testsigning-boot-configuration-option). Нужны Windows SDK SignTool и локальный WDK из шага сборки. Тест использует локальный сертификат, добавляет его в доверенные хранилища компьютера, подписывает SYS, пересоздаёт каталог и подписывает CAT. Используйте отдельную копию сборки. Скрипт не меняет параметры загрузки.

~~~powershell
.\driver\install.ps1 -TestDriver
~~~

## Удаление

~~~powershell
.\driver\uninstall.ps1
~~~

Для удаления тестового сертификата проекта добавьте -RemoveTestCertificate. Пакет может остаться в хранилище драйверов Windows.
