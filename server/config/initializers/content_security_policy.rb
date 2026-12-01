Rails.application.configure do
  config.content_security_policy do |policy|
    policy.default_src :self
    policy.script_src :self, :wasm_unsafe_eval
    policy.style_src :self
    policy.img_src :self, :data
    policy.connect_src :self, URI(config.x.oaci_chart.tiles).then { "#{it.scheme}://#{it.host}" }
    policy.object_src :none
    policy.base_uri :self
    policy.frame_ancestors :self
  end

  config.content_security_policy_nonce_generator = ->(_request) { SecureRandom.base64(16) }
  config.content_security_policy_nonce_directives = %w[script-src style-src]
end
