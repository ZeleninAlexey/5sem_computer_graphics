# Локальные зависимости

Исходники перенесены из уже загруженных зависимостей стартового проекта.

| Библиотека | Версия | Исходный репозиторий |
| --- | --- | --- |
| GLFW | 3.5.1 | https://github.com/glfw/glfw |
| Dear ImGui | v1.92.9 | https://github.com/ocornut/imgui |
| vk-bootstrap | v1.4.321 | https://github.com/charles-lunarg/vk-bootstrap |
| VulkanMemoryAllocator | v3.4.0 | https://github.com/GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator |

MSBuild собирает только файлы, перечисленные в lab1.vcxproj. Сборочные файлы сторонних библиотек не вызываются. GLFW содержит реализации разных графических контекстов, однако приложение создаёт окно GLFW_NO_API и рисует только через Vulkan.

Лицензии сохранены в соответствующих каталогах. Комментарии сторонних исходников сохранены вместе с кодом библиотек.
