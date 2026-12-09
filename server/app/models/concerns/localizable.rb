module Localizable
  extend ActiveSupport::Concern

  class_methods do
    def find_by(base_slug:, locale: I18n.locale)
      entries_by_locale_and_base_slug[[ locale.to_sym, base_slug ]]
    end

    private
      def entries_by_locale_and_base_slug
        entries = all
        source, index = @entries_index
        return index if source.equal?(entries)

        index = entries.each_with_object({}) do |entry, map|
          map[[ entry.locale, entry.base_slug ]] ||= entry
        end
        @entries_index = [ entries, index ]
        index
      end
  end

  def locale
    @locale ||= begin
      suffix = slug[/\.([a-z]{2,3})\z/, 1]&.to_sym
      I18n.available_locales.include?(suffix) ? suffix : I18n.default_locale
    end
  end

  def locale_parameter
    locale unless locale == I18n.default_locale
  end

  def base_slug
    @base_slug ||= slug.delete_suffix(".#{locale}")
  end
end
