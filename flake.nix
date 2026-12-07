{
  description = "Logos evm_keystore_ui — the one surface that creates, imports, exports and deletes accounts.";

  inputs = {
    logos-module-builder.url = "github:logos-co/logos-module-builder";
    keystore_module = {
      url = "github:logos-co/logos-evm-keystore-module";
      inputs.logos-module-builder.follows = "logos-module-builder";
    };
    # The keys app is the manager's custodian: it decides open and unlock requests.
    signer_manager_module = {
      url = "github:logos-co/logos-signer-manager-module";
      inputs.logos-module-builder.follows = "logos-module-builder";
      inputs.keystore_module.follows = "keystore_module";
    };
    # contracts/intents.lidl, for the backend's modules().bind_intents(): the
    # file only, so it builds nothing of intents_module.
    logos-intents-module.url = "github:logos-co/logos-intents-module";
    logos-intents-module.inputs.logos-module-builder.follows = "logos-module-builder";
  };

  # mkLogosQmlModule, NOT mkLogosModule: the generic builder compiles the plugin but never
  # assembles the QML, and the .lgx step then fails with "view file not found".
  outputs = inputs@{ logos-module-builder, logos-intents-module, ... }:
    let
      app = logos-module-builder.lib.mkLogosQmlModule {
        src = ./.;
        configFile = ./metadata.json;
        flakeInputs = inputs;
      };
      # tests/intents-module.mjs: an app whose backend asks for this app's intents through
      # intents_module, and answers wallets.unlock in the Signer app's place. ui-tests open it
      # beside this app. Basecamp opens a request only within 2 s of a click in the asking app's
      # screen, and --intents-attention interactive asks that of every app, these too: the tests
      # click first, as a person would.
      probe = logos-module-builder.lib.mkLogosQmlModule {
        src = ./tests/fixtures/intent-probe;
        configFile = ./tests/fixtures/intent-probe/metadata.json;
        flakeInputs = {
          inherit logos-module-builder logos-intents-module;
          inherit (inputs) signer_manager_module keystore_module;
        };
      };
      pkgsFor = system: logos-module-builder.inputs.nixpkgs.legacyPackages.${system};

      # The backend module takes intents_module's deliveries (the glue refuses them all while
      # EvmKeystoreUiBackend has no deliver()), and its own metadata.json, which intents_module
      # reads, provides both intents and asks for wallets.unlock.
      intentProvider = system:
        let
          pkgs = pkgsFor system;
          lm = logos-module-builder.inputs.logos-module.packages.${system}.default;
          built = app.packages.${system}.default;
          ext = if pkgs.stdenv.hostPlatform.isDarwin then "dylib" else "so";
        in pkgs.runCommand "evm-keystore-ui-intent-provider" { nativeBuildInputs = [ pkgs.jq lm ]; } ''
          set -euo pipefail
          plugin=${built}/lib/evm_keystore_ui_backend_plugin.${ext}
          methods=$(lm methods "$plugin" --json | jq -c '[.[].name]')
          test "$methods" = '["view_endpoint","deliver"]' \
            || { echo "FAIL: the backend module's methods are $methods"; exit 1; }
          # grep: 0 found it, 1 didn't, anything else couldn't read the plugin, which proves nothing.
          rc=0; grep -aq "has no QString deliver" "$plugin" || rc=$?
          case $rc in
            0) echo "FAIL: EvmKeystoreUiBackend has no deliver(), so every delivery is refused"; exit 1 ;;
            1) ;;
            *) echo "FAIL: could not read $plugin (grep exit $rc)"; exit 1 ;;
          esac
          echo "PASS: the backend module hands deliveries to EvmKeystoreUiBackend::deliver()"
          for intent in evm.accounts.manage keystore.accounts.open; do
            jq -e --arg i "$intent" '.provides | any(.intent == $i)' \
              ${built}/lib/evm_keystore_ui_backend/metadata.json > /dev/null \
              || { echo "FAIL: the backend's metadata.json does not provide $intent"; exit 1; }
            echo "PASS: the backend's metadata.json provides $intent"
          done
          jq -e '.uses | any(.intent == "wallets.unlock")' \
            ${built}/lib/evm_keystore_ui_backend/metadata.json > /dev/null \
            || { echo "FAIL: the backend's metadata.json does not ask for wallets.unlock"; exit 1; }
          echo "PASS: the backend's metadata.json asks for wallets.unlock"
          touch $out
        '';

      # src/access_deliveries.h, the open requests waiting for the person, as a table: plain C++,
      # so no host is needed.
      accessDeliveries = system: (pkgsFor system).runCommandCC "evm-keystore-ui-access-deliveries" { } ''
        $CXX -std=c++17 -Wall -Werror -I${./src} ${./tests/unit/access_deliveries_test.cpp} -o test
        ./test
        touch $out
      '';

      # tests/backend: EvmKeystoreUiBackend itself against fakes of the SDK the builder generates:
      # what an unload waits for and answers, and that nothing new starts once it has begun.
      backendTests = system:
        let pkgs = pkgsFor system;
        in pkgs.stdenv.mkDerivation {
          name = "evm-keystore-ui-backend-tests";
          src = ./.;
          nativeBuildInputs = [ pkgs.cmake pkgs.ninja ];
          buildInputs = [ pkgs.qt6.qtbase pkgs.qt6.qtremoteobjects ];
          dontWrapQtApps = true;
          cmakeDir = "../tests/backend";
          doCheck = true;
          checkPhase = "./lifecycle_test";
          installPhase = "touch $out";
        };

      # src/intent_answer.h, an answer to intents_module sent until it has it, against a fake
      # intents_module: plain C++, so no host is needed.
      intentAnswer = system: (pkgsFor system).runCommandCC "evm-keystore-ui-intent-answer" { } ''
        $CXX -std=c++17 -Wall -Werror -I${./src} ${./tests/unit/intent_answer_test.cpp} -o test
        ./test
        touch $out
      '';
    in
    # x86_64-windows is a cross target: no probe, runner or check there.
    app // {
      packages = builtins.mapAttrs (system: packages:
        if system == "x86_64-windows" then packages
        else packages // { intent-probe = probe.packages.${system}.install; }) app.packages;
      apps = builtins.mapAttrs (system: apps:
        if system == "x86_64-windows" || !(apps ? ui-tests) then apps else apps // {
          ui-tests = {
            type = "app";
            program = toString ((pkgsFor system).writeShellScript "run-logos-ui-tests-with-intent-probe" ''
              exec ${apps.ui-tests.program} --module ${probe.packages.${system}.install} --intents-attention interactive "$@"
            '');
          };
        }) app.apps;
      checks = builtins.mapAttrs (system: checks:
        if system == "x86_64-windows" then checks
        else checks // {
          intent-provider = intentProvider system;
          access-deliveries = accessDeliveries system;
          intent-answer = intentAnswer system;
          backend-tests = backendTests system;
        }) app.checks;
    };
}
