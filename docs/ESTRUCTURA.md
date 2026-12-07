# Estructura del proyecto

```
seminuevos/
│
├── main.cpp                         Punto de entrada: crea la QApplication y arranca la raíz de composición
├── CMakeLists.txt                   Build: una biblioteca estática por capa + el ejecutable + las pruebas
├── docker-compose.yml               PostgreSQL (y Adminer) para desarrollo
├── .env.example                     Plantilla del .env: conexión, usuarios de prueba, almacén, navegación libre
├── desktop-win-car-dealership_es_MX.ts   Traducciones (Qt Linguist)
├── README.md                        Cómo correr la app y las pruebas
│
├── cmake/                           Reglas del build y de la arquitectura
│   ├── SeminuevosLayers.cmake       Helper: una capa = una carpeta = una biblioteca con solo sus módulos de Qt
│   ├── SeminuevosFront.cmake        Regla que reparte el front entre lógica (presenters) y vistas (widgets)
│   ├── CheckArchitecture.cmake      Prueba `architecture`: quién puede incluir a quién, disco en vistas, .ui limpios
│   └── architecture-allowlist.txt   Excepciones conocidas a la prueba (hoy vacío; solo puede encogerse)
│
├── docs/                            Guías del equipo
│   └── ESTRUCTURA.md                Este archivo
│
├── init-db/                         Scripts que Docker corre al crear la base (en orden por su número)
│   ├── 00_schema.sql                Tablas, llaves y CHECKs (también las cuentas de dinero y su bitácora)
│   ├── 10…15_*_cat.sql              Catálogos: marcas, combustibles, tipos/subtipos, checklist, mantenimientos,
│   │                                tipos de gasto operativo
│   └── 90_global_configurations.sql Parámetros globales: UMA y tope de efectivo (valores iniciales)
│
├── resources/                       Todo lo que se compila dentro del ejecutable (Resources.qrc)
│   ├── Resources.qrc                Índice de recursos (:/icons, :/styles, :/templates, :/resources/images)
│   ├── icons/                       Íconos PNG de botones y menú
│   ├── images/                      Logo y fondo del login
│   ├── styles/                      Hojas de estilo
│   │   ├── global-style-clean.qss   Hoja global de la app (se aplica al entrar)
│   │   ├── login.qss                Hoja propia del login
│   │   ├── vehicle-card.qss         Hoja propia de la tarjeta del inventario
│   │   └── README.md                Sistema de diseño: colores, tipografía, componentes
│   ├── templates/                   Plantillas HTML que se imprimen a PDF: contrato y recibos de mantenimiento
│   │                                y de gasto
│   └── request_issuance_cfdi.html   Formulario de solicitud de CFDI (autofactura)
│
├── include/ + src/                  CÓDIGO, por capas (hexagonal). Dentro de cada capa, una carpeta por
│   │                                módulo (inventory, auth…) y common/ para lo que usan varios.
│   │                                Back: .h en include/ y .cpp en src/, con el mismo árbol
│   │
│   ├── domain/                      NÚCLEO: reglas del negocio. Solo QtCore; no conoce a nadie
│   │   ├── common/                  Lo que usan varios módulos
│   │   │   ├── value_objects/       enums, CatalogRef, ValidationResult, FileFacts, CashLimitTerms (UMA y tope),
│   │   │   │                        MoneyAmount (importe que cabe en NUMERIC(12, 2), en centavos)
│   │   │   └── rules/
│   │   │       └── cashpaymentlimit  Tope de pago en efectivo: el que fija el Administrador, nunca más de 3,210 UMA (LFPIORPI)
│   │   ├── finance/                 Módulo Finanzas: los gastos operativos y dónde está el dinero (Caja Chica
│   │   │   │                        en efectivo, Cantidad Banco por transferencia y Caja Fuerte)
│   │   │   ├── model/
│   │   │   │   └── operationalexpense  Un gasto operativo: tipo, factura, subtotal y método de pago
│   │   │   ├── value_objects/       expenseamounts (subtotal, IVA del 16 % y total: el único lugar que hace la
│   │   │   │                        cuenta), expensetrend (cambio de los egresos contra el mes anterior),
│   │   │   │                        cashaccount (las tres cuentas), cashmovement (entrada o salida, con signo)
│   │   │   └── rules/               financeaccess (solo el Administrador usa Finanzas), cashflowrules (qué mueve
│   │   │                            cada operación: compra, corrección, venta, enganche, mantenimiento, gasto),
│   │   │                            cashmovementpolicy (saldos iniciales, ingreso y retiro de Caja Fuerte: nada
│   │   │                            saca más de lo que hay)
│   │   ├── settings/                Configuraciones (US-07.1)
│   │   │   ├── value_objects/       systemparameter: los parámetros del negocio (UMA y tope de efectivo)
│   │   │   └── rules/               systemparameterpolicy (qué valor acepta cada uno), settingsaccess (solo el
│   │   │                            Administrador), useraccountpolicy (usuario, contraseña, propio rol y cuenta)
│   │   └── inventory/               Módulo Inventario
│   │       ├── model/               Entidades con sus invariantes
│   │       │   ├── vehicle           Vehicle (abstracta): datos comunes, validate() como Template Method, contrato
│   │       │   ├── counterparty      Vendedor o propietario (contraparte)
│   │       │   ├── vehicleconditions Especificaciones del Paso 2 (combustible, transmisión, A.C.…)
│   │       │   ├── inspection(item)  Checklist de condición
│   │       │   ├── vehiclebuilder    Único que decide qué subclase crear; valida por paso
│   │       │   ├── vehiclevisitor    Visitor para tratar cada rama sin preguntar su tipo
│   │       │   ├── acquisition/
│   │       │   │   └── acquiredvehicle   Rama compra: precios, tipo y método de pago, tope de efectivo
│   │       │   └── consignment/
│   │       │       └── consignedvehicle  Rama consignación: precio base y comisión
│   │       ├── value_objects/       VehicleImage, VehicleDocument, ContractData
│   │       └── rules/
│   │           ├── uploadformatpolicy  Formatos admitidos de fotos y documentos
│   │           └── vehiclerecordaccess Qué ve y qué puede hacer cada rol en el expediente (único lugar)
│   │
│   ├── application/                 NÚCLEO: casos de uso. Solo QtCore; no conoce adaptadores ni widgets.
│   │   │                            En cada módulo: dto/ (datos que cruzan la frontera, uno por caso de uso),
│   │   │                            ports/ (interfaces que el núcleo necesita de afuera: los "repositorios")
│   │   │                            y services/ (los casos de uso)
│   │   ├── common/
│   │   │   ├── dto/                 catalogoptiondto (opción de un catálogo), uploaddtos (archivos)
│   │   │   └── ports/               filestorage: todo el acceso a disco (almacén, miniaturas, temporales)
│   │   ├── auth/                    Inicio de sesión
│   │   │   ├── dto/                 authdtos
│   │   │   ├── ports/               userdirectory, passwordhasher
│   │   │   └── services/            authenticationservice
│   │   ├── finance/                 Módulo Finanzas: Gastos Generales y las cuentas de dinero
│   │   │   ├── dto/                 financedtos (catálogo de tipos, filtro, renglón de la tabla, resumen del mes,
│   │   │   │                        alta y factura), cashdtos (saldos, movimientos, apertura, ingreso y retiro)
│   │   │   ├── ports/               operationalexpenserepository, expensereceiptgenerator (recibo de pago),
│   │   │   │                        cashledger (lo que el Administrador mueve a mano)
│   │   │   └── services/            operationalexpenseservice (leer con filtros y resumen del mes, dar de alta,
│   │   │                            corregir la factura e imprimir el recibo de pago), cashledgerservice (saldos
│   │   │                            y bitácora; saldos iniciales una vez; Caja Fuerte)
│   │   ├── settings/                Configuraciones (US-07.1): parámetros del negocio y cuentas de usuario
│   │   │   ├── dto/                 settingsdtos (parámetros, en centésimos), useraccountdtos (cuentas)
│   │   │   ├── ports/               settingsrepository (#83, #84), useraccountrepository
│   │   │   └── services/            systemsettingsservice (solo guarda lo que cambió, con conflicto si otro
│   │   │                            lo cambió), useradministrationservice (alta, nombre y rol, contraseña,
│   │   │                            activar y desactivar)
│   │   └── inventory/               Módulo Inventario
│   │       ├── dto/                 inventorydtos: filtro y tarjeta de la rejilla
│   │       ├── ports/               inventoryreader
│   │       ├── services/            inventoryservice: consultar el inventario con sus miniaturas
│   │       └── registration/        El formulario del vehículo: alta (las dos ramas) y expediente
│   │           │                    (consultarlo y corregirlo)
│   │           ├── dto/             registrationdtos (lo que captura cada paso y el resultado),
│   │           │                    catalogdtos (catálogos, checklist y UMA del asistente),
│   │           │                    recorddtos (expediente: qué deja ver cada rol y lo guardado)
│   │           ├── ports/           vehiclerepository, referencedatareader, contractgenerator,
│   │           │                    vehiclerecordreader (el expediente de un folio, para pintarlo)
│   │           └── services/        vehicleregistrationservice (valida, revisa VIN, copia archivos, guarda,
│   │                                deshace lo copiado si algo falla), vehiclerecordservice (el
│   │                                expediente: leerlo y corregirlo, conservando, copiando y
│   │                                borrando archivos) y registrationmapping (privado)
│   │
│   ├── adapters/                    Implementan los puertos. Primero la tecnología (cada una es su
│   │   │                            biblioteca, con solo su módulo de Qt), luego el módulo
│   │   ├── persistence/             PostgreSQL (Qt Sql)
│   │   │   ├── connectionpool        Una conexión por hilo; en Debug prohíbe SQL en el hilo de la interfaz
│   │   │   ├── auth/                sqluserdirectory (usuarios), devseeder (usuarios de prueba, solo desarrollo)
│   │   │   ├── common/              sqlcounterpartydirectory (búsqueda y actualización de personas compartidas)
│   │   │   ├── schemaupgrade         Pone al día una base creada con un init-db/ anterior (users.active, last_login,
│   │   │   │                        cuentas de dinero, método del enganche, cash_movements.expense_folio y maintenance_id)
│   │   │   ├── finance/             sqloperationalexpenserepository (gastos operativos, su catálogo, años y
│   │   │   │                        totales por mes; el alta saca el total de Caja Chica o Cantidad Banco en
│   │   │   │                        la misma transacción), cashledgerwriter (aplica movimientos dentro de la
│   │   │   │                        transacción de quien llama, solo si hay saldo), sqlcashledger (el puerto
│   │   │   │                        cashledger)
│   │   │   ├── settings/            settingskeys (llaves de global_configurations), activeadministrator (quien
│   │   │   │                        escribe sigue siendo Administrador activo), sqlsettingsrepository
│   │   │   │                        (parámetros, todo o nada, con el valor esperado en el WHERE),
│   │   │   │                        sqluseraccountrepository (cuentas: candado, quién actúa y último Administrador)
│   │   │   └── inventory/           sqlvehiclerepository (alta y corrección transaccionales, con versión),
│   │   │                            sqlcounterpartyrepository (contraparte: buscar, crear, corregir o religar),
│   │   │                            sqlinventoryreader (rejilla), sqlreferencedatareader (catálogos, UMA y tope),
│   │   │                            sqlvehiclerecordreader (el expediente de un folio, en una sola lectura)
│   │   ├── storage/                 Disco local (localfilestorage): almacén por VIN, miniaturas, temporales
│   │   ├── contract/                PDF del contrato: pdfcontractgenerator, datos de la agencia, número a letras;
│   │   │                            recibos de mantenimiento y de gasto (receiptpdf: lo que comparten)
│   │   └── security/                Hash PBKDF2 de contraseñas
│   │
│   ├── presentation/                FRONT. Solo en src/: el .ui, el .h, el .cpp y el presenter de cada
│   │   │                            pantalla viven juntos en su carpeta (MVP: el presenter decide, la
│   │   │                            vista solo pinta y avisa; ninguna vista toca base ni disco)
│   │   ├── shell/                   mainwindow (.ui/.h/.cpp): la cáscara (menú lateral, barra superior, pila de páginas:
│   │   │                            inventario, asistente de alta, expediente y Configuraciones)
│   │   ├── login/                   loginwindow (.ui/.h/.cpp), loginpresenter, iloginview.h
│   │   ├── common/                  Lo que usan todos los módulos
│   │   │   ├── components/          Componentes promovibles en Designer: sidebarmenuitem, navtabitem,
│   │   │   │                        outlinebutton, aspectratioimagelabel, wizardstepper (+ statefultextbutton, base)
│   │   │   ├── forms/               formsupport: marcar errores, foco, vigilar ediciones, llenar combos,
│   │   │   │                        pintar lo guardado, solo lectura (consulta) y campos bloqueados al editar
│   │   │   ├── navigation/          wizardnavigator: qué paso se ve, cuáles son válidos, palomitas y bloqueos;
│   │   │   │                        editsession: consulta o edición (FormMode) y si hay cambios sin guardar
│   │   │   └── tasks/               taskrunner y pooledtaskrunner: trabajo fuera del hilo de la interfaz
│   │   ├── finance/                 Menú Finanzas (solo Administrador)
│   │   │   ├── financeview (.ui/.h/.cpp), financepresenter, ifinanceview.h
│   │   │   │                        La página Gastos Generales: filtros de Periodo y Año, tarjeta Total
│   │   │   │                        Egresos del mes, tabla de gastos (Factura y No. Factura se corrigen en la
│   │   │   │                        tabla) e Imprimir (recibo de pago)
│   │   │   └── addexpensedialog (.ui/.h/.cpp)   El modal "Agregar Gasto"
│   │   ├── settings/                Menú Configuraciones (solo Administrador, US-07.1)
│   │   │   ├── settingsview (.ui/.h/.cpp)   La página: parámetros, saldos y usuarios
│   │   │   ├── systemsettingswidget (.ui/.h/.cpp), systemsettingspresenter, isystemsettingsview.h
│   │   │   │                        Los parámetros (#82): solo lectura hasta Editar, Guardar / Cancelar
│   │   │   ├── cashbalanceswidget (.ui/.h/.cpp), cashmovementdialog (.ui/.h/.cpp),
│   │   │   │                        cashbalancespresenter, icashbalancesview.h   Los saldos: Caja Chica,
│   │   │   │                        Cantidad Banco y Caja Fuerte, saldos iniciales, ingreso, retiro y movimientos
│   │   │   └── usermanagementwidget (.ui/.h/.cpp), useraccountdialog (.ui/.h/.cpp),
│   │   │                            usermanagementpresenter, iusermanagementview.h   Los usuarios
│   │   └── inventory/               Menú Inventario
│   │       ├── inventoryview (.ui/.h/.cpp), inventorypresenter, iinventoryview.h
│   │       │                        La página: pestañas, filtros y rejilla
│   │       ├── vehicleitemlist (.ui/.h/.cpp)   La tarjeta de un vehículo
│   │       ├── registration/        Asistente "Registrar Vehículo", común a Adquisición y Consignación
│   │       │   ├── vehiclewizardview (.ui/.h/.cpp), vehiclewizardpresenter, ivehiclewizardview.h
│   │       │   │                    El marco: stepper, pasos, aviso y botones; navegación y registro
│   │       │   ├── vehicleformpresenter, ivehicleformview.h   Base abstracta del formulario por
│   │       │   │                    pasos que comparten el alta y el expediente (Template Method)
│   │       │   ├── wizardsteppresenter, istepview.h   Base abstracta de un paso
│   │       │   └── steps/
│   │       │       ├── details/     Paso 1: vehicledetailsview (.ui/.h/.cpp), vehicledetailspresenter,
│   │       │       │                ivehicledetailsview.h  (vehículo, contraparte y factura; en medio, la sección de la rama)
│   │       │       ├── conditions/  Paso 2: vehicleconditionsview (.ui/.h/.cpp), conditionchecklistrow,
│   │       │       │                vehicleconditionspresenter, ivehicleconditionsview.h
│   │       │       └── files/       Paso 3: vehiclefilesview (.ui/.h/.cpp), vehiclefilespresenter,
│   │       │                        ivehiclefilesview.h  (galería y documentos)
│   │       ├── record/              Expediente de un vehículo ("Detalles" en una tarjeta): consulta y edición
│   │       │   └── vehiclerecordview (.ui/.h/.cpp), vehiclerecordpresenter, ivehiclerecordview.h
│   │       │                        El marco: pestañas libres, Volver y, para el Administrador, Editar
│   │       │                        (Guardar cambios / Cancelar); usa las MISMAS tres páginas del alta,
│   │       │                        pinta lo guardado y el rol decide qué se ve (operación, historial)
│   │       ├── acquisition/         Solo lo de Adquisición (dentro del Paso 1)
│   │       │   ├── acquisitiontermssection (.ui/.h/.cpp)   Archivo de factura, precio de compra,
│   │       │   │                                           tipo y método de pago, precio de venta
│   │       │   ├── acquisitiontermspresenter, iacquisitiontermsview.h   Botones de factura (subir,
│   │       │   │                                           ver) y CFDI
│   │       │   └── invoiceattachment                       Regla de la autofactura (factura después del CFDI)
│   │       ├── consignment/         Solo lo de Consignación (dentro del Paso 1)
│   │       │   └── consignmenttermssection (.ui/.h/.cpp)   Precio base y comisión
│   │       └── maintenance/         Historial de mantenimientos (dentro del Paso 1, entre sus dos
│   │           │                    tarjetas; el alta lo oculta)
│   │           └── maintenancehistorytablewidget (.ui/.h/.cpp)   La tabla con "Agregar Mantenimiento"
│   │                                                             e "Imprimir"
│   │
│   └── app/                         Raíz de composición: lo único que conoce todas las capas
│       ├── appsettings              Lee el .env (conexión, almacén, banderas de desarrollo)
│       └── compositionroot          Crea adaptadores, servicios y presenters, y decide qué ventana se ve
│
├── src/README.md                    Guía anterior de backend (3-Tier); ya no refleja la arquitectura actual
│
└── tests/                           Pruebas QtTest; cada una enlaza solo la capa que prueba
    ├── CMakeLists.txt               Registro de pruebas en ctest
    ├── domain/                      Reglas del negocio: vehículos, polimorfismo, tope de efectivo, formatos
    ├── application/                 Casos de uso con puertos falsos (login, registro)
    ├── presentation/                Presenters con vistas falsas + humo de las pantallas con widgets reales
    ├── adapters/                    Disco real en carpeta temporal; integración con PostgreSQL (opcional)
    └── support/                     Dobles de prueba compartidos
        ├── fakes.h                  Puertos falsos, TaskRunners de prueba, vistas falsas de login e inventario
        ├── wizardfakes.h            Vistas falsas del asistente
        └── registrationfixtures.h   Una captura válida del asistente
```

**Fuera del repositorio** (las ignora git): `build/` (compilación), `storage/` (fotos y documentos guardados, por VIN) y `.env` (configuración local).

**Regla de dependencias, en una línea:** `presentation → application → domain ← adapters`, y `app/` arma todo. Las vistas nunca tocan `adapters/`, SQL ni el disco.

**Dónde va cada cosa en el front:** cambiar cómo se ve una pantalla (mover un campo, un texto, un botón) es su `.ui` en Designer; los colores y tamaños, el `.qss` de `resources/styles/`; conectar un botón o un componente nuevo, la vista (`.h/.cpp`); qué pasa cuando el usuario hace algo, el presenter. Lo que solo existe en una rama del asistente va en la carpeta de esa rama (`inventory/acquisition/` o `inventory/consignment/`), como una sección con su propio `.ui` que el paso promueve en el suyo.

**Módulos:** cada menú de la app (Inventario, Comercial, Finanzas, Reportes) es un módulo con su carpeta dentro de cada capa. Comercial, Finanzas y Reportes nacen con su primera pantalla. Lo de `common/` no depende de ningún módulo; un módulo puede usar `common/` y el dominio de otro módulo (las ventas, por ejemplo, van a usar `Vehicle`).
