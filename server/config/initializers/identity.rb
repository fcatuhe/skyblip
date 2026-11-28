Rails.application.config.x.identity.server_private_key =
  if Rails.env.local?
    "5d23819c3300d895cd6ca317789db5cba92adaf4ef7b5fbe00cbc8d946d243d5"
  else
    Rails.application.credentials.dig(:identity, :server_private_key)
  end

Rails.application.config.after_initialize do
  Identity::ServerKey.current if Identity::ServerKey.configured?
end
