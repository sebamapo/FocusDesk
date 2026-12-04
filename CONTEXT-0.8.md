# FocusDesk 0.8 — contexto, intervención y analítica

## Reglas de títulos

Abre Settings → Contexto, inactividad y alertas → Crear regla de título. El ejecutable puede quedar vacío (todos), ser un nombre como chrome.exe o una ruta completa. Elige Comodín para un patrón de título completo como *Documentation* o Expresión regular para una coincidencia regex. Las comparaciones ignoran mayúsculas por defecto. Puedes probar un título de muestra antes de guardar.

Las reglas habilitadas se ordenan por prioridad descendente; en empate gana el ID menor. La primera coincidencia prevalece siempre sobre la categoría del ejecutable, incluso para permitir una ventana de un programa generalmente restringido. Se cachean las expresiones compiladas y se actualizan al guardar. El patrón está limitado a 256 caracteres y la evaluación tiene límites de trabajo/profundidad de PCRE.

Los títulos de hasta 1024 caracteres sólo se leen cuando existen reglas activas y la opción de contexto está habilitada. Se evalúan en memoria. La tabla de actividad conserva la categoría y el ID de regla aplicados, no el texto del título. Editar o borrar una regla cambia las coincidencias futuras; los registros ya clasificados conservan su categoría de contexto. Las filas Contexto de título son de sólo lectura para evitar que una asignación general de ejecutable aparente cambiar esa clasificación específica.

Category Management ahora incluye Cuenta como tiempo productivo, independiente de Restrict during Focus Mode. Los informes y el mapa anual usan ese atributo, excluyendo categorías restringidas. Trabajo, Reunión y Lectura comienzan productivas; Descanso comienza no productivo. Se respetan categorías existentes con esos nombres. El foco profundo conserva su acreditación productiva independiente.

## Inactividad y retorno

Pausar registro por inactividad y clasificar al volver está activado por defecto. El umbral inicial es 10 minutos; una preferencia de versiones anteriores se conserva. Al alcanzarlo, se pausa la captura automática y se abre un bloque desde la última entrada, limitado al inicio del seguimiento actual para no incluir tiempo anterior que la app no observó. Los registros automáticos del período de gracia se recortan transaccionalmente para no acreditar trabajo inexistente. No se modifican sessions, session_segments ni deep_work_spans al clasificar ese bloque.

Windows registra teclado y mouse mediante Raw Input dirigido a la ventana de la app, incluso oculta en bandeja. Sólo se utiliza la llegada de un evento para detectar el retorno, sin leer ni guardar códigos de teclas o coordenadas. GetLastInputInfo aporta la edad de inactividad y sirve de respaldo con resolución aproximada de un segundo si no llega el evento nativo.

Al volver aparece el diálogo modal para elegir una categoría. Guardar inserta una única fila manual en la tabla original activity, con origen manual_idle y vínculo al bloque; puede quedar como Reunión, Lectura, Descanso u otra categoría. No registrar descarta el bloque. Más tarde lo conserva pendiente, accesible desde Clasificar bloques pendientes. El temporizador de trabajo pausado sigue pausado: su reanudación es manual.

Los bloques abiertos se checkpointan mientras la app observa inactividad. Si hubo un cierre inesperado, al reiniciar se recuperan hasta el último checkpoint, sin añadir automáticamente el tiempo posterior al proceso. Los intervalos manuales entran en informes y CSV con su origen; si se superponen a un tramo de foco profundo existente, el informe ajustado mantiene la prioridad del foco y evita doble conteo.

## Modo Estricto

Es una opción nueva y empieza desactivada. Actívala en el panel de contexto. Interviene sólo cuando existe una sesión de trabajo en ejecución con al menos 600 000 ms efectivos acumulados. No actúa en pausas, descansos ni sesiones finalizadas. Minimizar es la acción predeterminada; solicitar cierre es una selección explícita. El cierre normal usa WM_CLOSE: la otra aplicación puede pedir guardar o rechazarlo. Nunca se mata un proceso.

Antes de intervenir se revalidan ventana en primer plano, PID, ejecutable y título. La app no interviene sobre sus propias ventanas ni sobre el escritorio/shell. Se registra cada transición restringida que genera un intento, con hora, app, sesión, categoría, regla, acción y resultado solicitado/rechazado. El intento se audita aunque el seguimiento automático de apps esté pausado; esto corresponde a la operación explícita del Modo Estricto. No se repite una solicitud sobre el mismo contexto hasta que cambia.

La línea diaria muestra marcadores de auditoría y tooltips. Solicitado significa que Windows aceptó la petición asíncrona, no que la otra app necesariamente terminó cerrándose. Las notificaciones se limitan por app y respetan Enable Desktop Notifications. Las ventanas elevadas/protegidas pueden rechazar una operación.

## Contexto semántico de Calendar

Una sesión finalizada con más de 600 000 ms efectivos solicita un título opcional. Guardar sustituye el summary del evento por el texto introducido antes de encolar; Usar nombre de la sesión o cerrar el diálogo conserva el título anterior. La sesión espera de forma duradera hasta resolver ese paso. Si se cierra la app mientras espera, el diálogo vuelve al reiniciar.

El ID de evento y los recibos de sincronización no cambian, por lo que se mantiene la protección contra duplicados. Las sesiones de exactamente 10 minutos conservan el envío automático de 0.7 sin este diálogo adicional. Las colas existentes de 0.7 mantienen su estado y título; no se vuelve a pedir contexto de eventos ya encolados. Siguen aplicándose los permisos y la conexión de Calendar.

## Tendencias, fatiga y metas

Actividad incluye comparación mediante Qt Charts de tiempo productivo y restringido con el período anterior adyacente: día anterior para Hoy/Ayer, otros siete días para Últimos 7 días y mes calendario anterior para Este mes. El filtro de categoría también se aplica a la comparación. Se muestran Δ% y el Top Distracción por mayor aumento absoluto de tiempo. Cuando la base anterior es cero se indica Nuevo; no se presenta un porcentaje infinito.

La comparación usa tablas temporales de SQLite en el hilo del repositorio. La interfaz recibe agregados, sin cargar el historial completo en RAM. Los marcadores de intervención siguen el día elegido en la línea, independientemente de la categoría filtrada para conservar la auditoría.

Las alertas de fatiga están activadas por defecto a los 90 minutos de uso continuo observado. El umbral admite 15–240 minutos. Se emite una alerta por tramo continuo; descanso, inactividad, bloqueo o un hueco de captura reinician el contador. Sólo se acumula mientras el seguimiento o una sesión de trabajo permiten observar el uso, sin acreditar tiempo desconocido tras reiniciar.

La meta productiva diaria inicia en cuatro horas, admite 0,25–16 horas y puede desactivar su aviso. La suma SQL usa la misma clasificación y superposición que los informes. Al comprobar que alcanza la meta, SQLite registra atómicamente el logro y se notifica una vez por día, también después de reiniciar. Cambiar la meta durante ese día no genera otra felicitación si ya se registró el logro. Ambas alertas respetan el interruptor global de notificaciones de escritorio.

## Migración, respaldo y validación

La base pasa a versión 4. Antes de migrar se crea focusdesk.sqlite.before-context-v4-<id>.sqlite. Se añaden title_rules, idle_blocks, interventions, daily_achievements, atributos de origen/contexto en activity, is_productive en categories y la compuerta ready_for_sync en deep_sessions. Historial, categorías, permisos y conexión existentes se conservan. Continúa usando 0.8 después de actualizar: versiones anteriores no abren la nueva base.

Las pruebas cubren migraciones desde versiones 1 y 3; validación y prioridad de reglas; precedencia sobre ejecutables; conservación de contexto histórico; asignación manual atómica sin alterar foco; recuperación del título pendiente tras reiniciar; bloqueo limitado a la fase profunda y deduplicación de intentos; contadores de fatiga; tendencias SQL y logros persistentes; formularios y diálogos Qt. El envío a Google usa la API simulada de las pruebas existentes; no se declara una operación de validación con la cuenta real.

La prueba nativa de minimizar una ventana independiente sigue siendo optativa por las restricciones de activación del escritorio de ejecución. No se han cerrado aplicaciones del usuario durante las pruebas. Comprueba las intervenciones en tu sesión normal de Windows con una ventana de prueba y Minimizar antes de seleccionar cierre.

Referencias técnicas: [Raw Input](https://learn.microsoft.com/en-us/windows/win32/inputdev/using-raw-input), [WM_CLOSE](https://learn.microsoft.com/en-us/windows/win32/winmsg/wm-close).
