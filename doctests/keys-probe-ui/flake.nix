{
  description = "keys_probe_ui — doc-test fixture: the app that loads keys_probe and, from its backend, sends its requests to the keys app.";

  inputs = {
    logos-module-builder.url = "github:logos-co/logos-module-builder";
    # contracts/intents.lidl, for the backend's modules().bind_intents(): the file only.
    logos-intents-module = {
      url = "github:logos-co/logos-intents-module";
      inputs.logos-module-builder.follows = "logos-module-builder";
    };
  };

  outputs = inputs@{ logos-module-builder, ... }:
    logos-module-builder.lib.mkLogosQmlModule {
      src = ./.;
      configFile = ./metadata.json;
      flakeInputs = inputs;
    };
}
