class PresentationTool < ApplicationTool
  class << self
    private
      def locale_schema(description)
        { type: "string", enum: I18n.available_locales.map(&:to_s), description: }
      end

      def with_admin(server_context)
        if (actor = admin(server_context))
          yield actor
        else
          admins_only
        end
      end

      def with_presentation(server_context, id:)
        with_admin(server_context) do |actor|
          if (presentation = Presentation.includes(:translations).find_by(id:))
            yield presentation, actor
          else
            refused "No presentation has id #{id}"
          end
        end
      end
  end
end
