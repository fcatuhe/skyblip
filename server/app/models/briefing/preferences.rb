class Briefing::Preferences
  def self.locales = I18n.available_locales.map(&:to_s)
end
