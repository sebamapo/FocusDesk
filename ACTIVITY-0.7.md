# FocusDesk 0.7 — actividad visual y foco profundo

## Uso

Abre Actividad. Arriba están los gráficos interactivos por categoría y las cinco aplicaciones con más tiempo. Pasa el cursor para ver duración; pulsa una porción de la dona para filtrar esa categoría. Selecciona Hoy, Ayer, Últimos 7 días (incluido hoy) o Este mes. El selector de categoría filtra gráficos, tablas y CSV.

Debajo aparecen el mapa anual de productividad y la línea de 24 horas. El mapa usa la categoría productiva de fábrica (ID estable 1, aunque se renombre, siempre que no esté restringida) y el trabajo efectivo de sesiones profundas. Cada celda muestra fecha y tiempo al pasar el cursor; el año es seleccionable. El mapa anual es independiente del período/categoría para conservar su contexto anual. La línea muestra el día elegido dentro del período: verde para trabajo sin pausas de sesiones profundas; rojo para transiciones originales hacia apps de categorías restringidas, aunque el informe productivo haya superpuesto ese tiempo. La línea conserva todas las categorías para permitir ese contraste.

Las tablas están debajo de todas las visualizaciones. Cambia categorías haciendo doble clic en una celda de categoría. Se eliminaron Categorize current app, Change app category y el selector global de apps en Ajustes. Category Management conserva creación, nombre y restricción de categorías; las asignaciones se hacen exclusivamente desde las filas de Actividad.

La tabla inferior ofrece Registros originales (por defecto) o Informe con foco profundo. Ambos muestran uso detectado de aplicaciones, sin intervalos de inactividad. Las filas originales se conservan para auditoría. Las filas ajustadas de foco tienen categoría productiva fija; puedes editar la asignación de la app desde un registro original. La tabla se pagina de 200 en 200 filas. Exportar a CSV, junto a ella, exporta todas las filas del período/categoría/vista elegidos, no sólo la página visible.

El CSV usa UTF-8 con BOM para Excel, conserva milisegundos y desplazamiento UTC en las horas locales e incluye Fecha, Hora de Inicio, Hora de Fin, Nombre del Ejecutable, Categoría, Duración (segundos), Ruta y Origen. Se escribe mediante QSaveFile en el hilo de SQLite; no bloquea el hilo de interfaz.

## Foco profundo y Calendar

Al terminar normalmente o con Finish una sesión de trabajo con al menos 600 000 ms efectivos (10 minutos sin pausas), la sesión se registra como profunda. Break, Cancel y sesiones interrumpidas no se sincronizan. Las sesiones menores se conservan localmente sin evento automático. No se envían retroactivamente sesiones de versiones anteriores sólo por actualizar la app.

La clasificación productiva se aplica exclusivamente a los intervalos trabajados, no a las pausas ni a toda la ventana entre inicio y fin. Los registros originales no se borran ni se cambia permanentemente la regla de una app. Los intervalos de foco sustituyen la clasificación en los informes sin sumar el mismo tiempo otra vez. Si no hubo registro de apps (por ejemplo, grabación pausada), se incluye como Foco profundo. Esto funciona localmente aunque Google no esté conectado.

Calendar recibe un evento retroactivo con el título de la sesión y sus horas reales de inicio y fin; la descripción indica los segundos efectivos sin pausas. Una sesión con pausas tiene un evento que abarca inicio-fin; el informe local y la línea sólo acreditan los tramos trabajados. La petición usa POST events.insert y un ID determinista por sesión. La cola se guarda de forma duradera, reintenta fallos transitorios y comprueba conflictos 409; los recibos locales evitan volver a encolarla tras completarse. Se utiliza el calendario preferido con permiso, el calendario FocusDesk o el principal si es escribible. Con el permiso de calendarios creados por la app, puede crear automáticamente FocusDesk si falta. Si faltan conexión o permisos, la sesión queda pendiente localmente; revisa Calendar → Connections. No se solicita consentimiento en una ventana emergente automática.

## Almacenamiento y validación

La base pasa a versión 3 con tablas deep_sessions y deep_work_spans. Se crea una copia consistente antes de migrar una base existente: focusdesk.sqlite.before-reports-v3-<id>.sqlite. Las versiones anteriores no abren la nueva base. Los datos de Google y las preferencias existentes se reutilizan.

Las consultas originales usan WHERE con límites de tiempo y recorren los resultados con un cursor. Los cálculos se preparan en tablas temporales de SQLite en disco; sólo los agregados, los tramos de foco y 200 filas de detalle pasan a la interfaz. El filtro de categoría se aplica en SQL. El borrado del historial también elimina las sesiones profundas locales, pero no eventos que ya existan en Google.

Las pruebas cubren el umbral de 10 minutos, pausas, cruce de medianoche, ausencia de doble conteo, conservación de interrupciones, paginación, filtros, CSV y recuperación de duplicados en la API simulada. El envío real depende de la conexión y los permisos de Google; no se declara una prueba con la cuenta real del usuario.

Los gráficos usan Qt Charts 6.8.3. Este módulo tiene opciones GPLv3/comercial, diferentes de la LGPL de otros módulos Qt usados antes. El paquete incluye su código correspondiente y licencias; no se ha publicado la app ni elegido una licencia de distribución pública para el código original. Consulta THIRD-PARTY-NOTICES.md antes de redistribuirla.

Referencias: [Qt Charts/licencias](https://doc.qt.io/qt-6.8/licensing.html), [Google Calendar events.insert](https://developers.google.com/workspace/calendar/api/v3/reference/events/insert).
