Rails.application.config.filter_parameters += [
  :passw, :email, :secret, :token, :_key, /\Akey\z/, :crypt, :salt, :certificate, :otp, :ssn, :cvv, :cvc, /\Acode\z/, :code_verifier
]
